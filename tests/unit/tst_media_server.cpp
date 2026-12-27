// 媒体服务器适配器 / 媒体库服务单测。
// 全部走 127.0.0.1 回环 mock 服务：不访问外网、不开 GUI、不弹窗、不播放音频。
// 断言依据是 JellyfinAdapter.cpp / PlexAdapter.cpp / MediaServerHttp.cpp 的实际请求。
#include <QtTest>

#include "core/AppPaths.h"
#include "core/CredentialStore.h"
#include "media/JellyfinAdapter.h"
#include "media/MediaLibraryService.h"
#include "media/MediaServerHttp.h"
#include "media/PlexAdapter.h"
#include "settings/Settings.h"

#include <QDir>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QUrlQuery>

#include <functional>
#include <memory>

using namespace palune;

namespace {

// 回环 mock：按请求返回预置报文，并记录收到的每个请求（方法/路径/头/体）。
class MockServer : public QTcpServer
{
public:
    struct Record {
        QByteArray verb;
        QByteArray path; // path?query
        QHash<QByteArray, QByteArray> headers;
        QByteArray body;
    };

    struct Response {
        int status = 200;
        QByteArray body;
        QByteArray contentType = "application/json";
        bool drop = false; // 收了请求但不回复，用于触发调用方超时
    };

    using Handler = std::function<Response(const Record &)>;

    explicit MockServer(QObject *parent = nullptr) : QTcpServer(parent) {}

    bool start() { return listen(QHostAddress::LocalHost, 0); }

    QUrl base() const
    {
        return QUrl(QStringLiteral("http://127.0.0.1:%1").arg(serverPort()));
    }

    void setHandler(Handler handler) { m_handler = std::move(handler); }

    // 当前 handler 收到的请求（按到达顺序）。
    QList<Record> requests;

protected:
    void incomingConnection(qintptr descriptor) override
    {
        auto *socket = new QTcpSocket(this);
        socket->setSocketDescriptor(descriptor);
        connect(socket, &QTcpSocket::readyRead, this, [this, socket]() { readFrom(socket); });
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        connect(socket, &QObject::destroyed, this, [this, socket]() { m_pending.remove(socket); });
    }

private:
    static QByteArray statusText(int status)
    {
        switch (status) {
        case 200:
            return "OK";
        case 204:
            return "No Content";
        case 401:
            return "Unauthorized";
        case 404:
            return "Not Found";
        case 500:
            return "Internal Server Error";
        default:
            return "Status";
        }
    }

    static bool takeRequest(QByteArray &buffer, Record *record)
    {
        const int headerEnd = buffer.indexOf("\r\n\r\n");
        if (headerEnd < 0)
            return false;
        const QList<QByteArray> lines = buffer.left(headerEnd).split('\n');
        const QList<QByteArray> requestLine = lines.value(0).trimmed().split(' ');
        if (requestLine.size() < 2)
            return false;
        record->verb = requestLine.at(0);
        record->path = requestLine.at(1);
        for (int i = 1; i < lines.size(); ++i) {
            const QByteArray line = lines.at(i).trimmed();
            const int colon = line.indexOf(':');
            if (colon <= 0)
                continue;
            record->headers.insert(line.left(colon).toLower().trimmed(),
                                   line.mid(colon + 1).trimmed());
        }
        const int length = record->headers.value("content-length").toInt();
        if (buffer.size() < headerEnd + 4 + length)
            return false;
        record->body = buffer.mid(headerEnd + 4, length);
        buffer.remove(0, headerEnd + 4 + length);
        return true;
    }

    void readFrom(QTcpSocket *socket)
    {
        QByteArray &buffer = m_pending[socket];
        buffer += socket->readAll();
        if (!m_handler)
            return;
        Record record;
        if (!takeRequest(buffer, &record))
            return;
        requests << record;
        const Response response = m_handler(record);
        if (response.drop)
            return;
        QByteArray out = "HTTP/1.1 " + QByteArray::number(response.status) + ' '
                         + statusText(response.status) + "\r\n";
        out += "Content-Type: " + response.contentType + "\r\n";
        out += "Content-Length: " + QByteArray::number(response.body.size()) + "\r\n";
        out += "Connection: close\r\n\r\n";
        out += response.body;
        socket->write(out);
        socket->disconnectFromHost();
    }

    Handler m_handler;
    QHash<QTcpSocket *, QByteArray> m_pending;
};

MockServer::Response okJson(const QJsonObject &object)
{
    MockServer::Response response;
    response.body = QJsonDocument(object).toJson(QJsonDocument::Compact);
    return response;
}

MockServer::Response okJson(const QJsonArray &array)
{
    MockServer::Response response;
    response.body = QJsonDocument(array).toJson(QJsonDocument::Compact);
    return response;
}

MockServer::Response okXml(const QByteArray &xml)
{
    MockServer::Response response;
    response.body = xml;
    response.contentType = "application/xml";
    return response;
}

MockServer::Response failure(int status)
{
    MockServer::Response response;
    response.status = status;
    response.body = "{}";
    return response;
}

QString pathOf(const MockServer::Record &record)
{
    return QString::fromLatin1(record.path).section(QLatin1Char('?'), 0, 0);
}

QString queryOf(const MockServer::Record &record)
{
    const QString text = QString::fromLatin1(record.path);
    const int index = text.indexOf(QLatin1Char('?'));
    return index < 0 ? QString() : text.mid(index + 1);
}

QString queryValue(const MockServer::Record &record, const QString &key)
{
    return QUrlQuery(queryOf(record)).queryItemValue(key);
}

QJsonObject parseJson(const QByteArray &body)
{
    return QJsonDocument::fromJson(body).object();
}

// 只接受连接后立刻断开的本地服务：客户端会立即拿到传输层错误。
// 比「连到没人监听的端口」快得多（后者在 Windows 上会拖数秒），仍然不碰外网。
class RejectingServer : public QTcpServer
{
public:
    RejectingServer() { listen(QHostAddress::LocalHost, 0); }

    QUrl url() const
    {
        return QUrl(QStringLiteral("http://127.0.0.1:%1").arg(serverPort()));
    }

protected:
    void incomingConnection(qintptr descriptor) override
    {
        auto *socket = new QTcpSocket(this);
        socket->setSocketDescriptor(descriptor);
        socket->abort(); // 不给任何 HTTP 响应
        socket->deleteLater();
    }
};

QUrl deadUrl()
{
    static RejectingServer server;
    return server.url();
}

// Jellyfin 登录成功响应
QJsonObject jellyfinLoginBody()
{
    return QJsonObject{{QStringLiteral("AccessToken"), QStringLiteral("tok-123")},
                       {QStringLiteral("User"), QJsonObject{{QStringLiteral("Id"),
                                                            QStringLiteral("user-1")}}}};
}

// 一条电影（含 MediaSources / MediaStreams）
QJsonObject jellyfinMovieItem()
{
    return QJsonObject{
        {QStringLiteral("Id"), QStringLiteral("movie-1")},
        {QStringLiteral("Name"), QStringLiteral("迷宫")},
        {QStringLiteral("Type"), QStringLiteral("Movie")},
        {QStringLiteral("RunTimeTicks"), 72000000000.0},
        {QStringLiteral("MediaSources"),
         QJsonArray{QJsonObject{
             {QStringLiteral("Id"), QStringLiteral("src-1")},
             {QStringLiteral("Container"), QStringLiteral("mkv")},
             {QStringLiteral("MediaStreams"),
              QJsonArray{QJsonObject{{QStringLiteral("Type"), QStringLiteral("Video")},
                                     {QStringLiteral("Codec"), QStringLiteral("h264")}},
                         QJsonObject{{QStringLiteral("Type"), QStringLiteral("Audio")},
                                     {QStringLiteral("Codec"), QStringLiteral("aac")}}}}}}},
    };
}

// 一集剧（无 MediaSources，走兜底分支）
QJsonObject jellyfinEpisodeItem()
{
    return QJsonObject{
        {QStringLiteral("Id"), QStringLiteral("ep-1")},
        {QStringLiteral("Name"), QStringLiteral("第一集")},
        {QStringLiteral("Type"), QStringLiteral("Episode")},
        {QStringLiteral("SeriesName"), QStringLiteral("长剧")},
        {QStringLiteral("ParentIndexNumber"), 2},
        {QStringLiteral("IndexNumber"), 3},
        {QStringLiteral("RunTimeTicks"), 15000000.0},
    };
}

// 把 PALUNE_PLEX_TV_BASE 指向本地 mock（PlexAdapter 的固定域名注入点），析构时还原。
class PlexTvOverride
{
public:
    explicit PlexTvOverride(const QUrl &base)
        : m_previous(qgetenv("PALUNE_PLEX_TV_BASE"))
        , m_hadPrevious(qEnvironmentVariableIsSet("PALUNE_PLEX_TV_BASE"))
    {
        qputenv("PALUNE_PLEX_TV_BASE", base.toString().toUtf8());
    }

    ~PlexTvOverride()
    {
        if (m_hadPrevious)
            qputenv("PALUNE_PLEX_TV_BASE", m_previous);
        else
            qunsetenv("PALUNE_PLEX_TV_BASE");
    }

private:
    QByteArray m_previous;
    bool m_hadPrevious = false;
};

// 媒体库配置目录重定向（service 用 AppPaths::configDir() 定位索引与缩略图）。
class ConfigDirOverride
{
public:
    explicit ConfigDirOverride(const QString &dir) { AppPaths::setConfigDirOverride(dir); }
    ~ConfigDirOverride() { AppPaths::setConfigDirOverride(QString()); }
};

// 凭据测试用独立 target 名，测完删除，避免污染真实的 Palune/media-server 条目。
class CredentialCleanup
{
public:
    CredentialCleanup(QString service, QString account)
        : m_service(std::move(service)), m_account(std::move(account))
    {
    }
    ~CredentialCleanup() { credential::remove(m_service, m_account); }

private:
    QString m_service;
    QString m_account;
};

// 把媒体服务器的凭据写入限定到测试专用 target，避免碰真实的 Palune/media-server。
class CredentialServiceOverride
{
public:
    explicit CredentialServiceOverride(const QString &service)
        : m_previous(qgetenv("PALUNE_MEDIA_CREDENTIAL_SERVICE"))
        , m_hadPrevious(qEnvironmentVariableIsSet("PALUNE_MEDIA_CREDENTIAL_SERVICE"))
    {
        qputenv("PALUNE_MEDIA_CREDENTIAL_SERVICE", service.toUtf8());
    }

    ~CredentialServiceOverride()
    {
        if (m_hadPrevious)
            qputenv("PALUNE_MEDIA_CREDENTIAL_SERVICE", m_previous);
        else
            qunsetenv("PALUNE_MEDIA_CREDENTIAL_SERVICE");
    }

private:
    QByteArray m_previous;
    bool m_hadPrevious = false;
};

// 凭据文件缝隙：让「认证成功 → 落会话 → 聚合成条目」在不带 Secret Service 的
// CI 容器里也能跑（生产不设该变量，凭据仍只进系统存储）。
class CredentialDirOverride
{
public:
    explicit CredentialDirOverride(const QString &dir)
        : m_previous(qgetenv("PALUNE_CREDENTIAL_DIR"))
        , m_hadPrevious(qEnvironmentVariableIsSet("PALUNE_CREDENTIAL_DIR"))
    {
        qputenv("PALUNE_CREDENTIAL_DIR", dir.toUtf8());
    }

    ~CredentialDirOverride()
    {
        if (m_hadPrevious)
            qputenv("PALUNE_CREDENTIAL_DIR", m_previous);
        else
            qunsetenv("PALUNE_CREDENTIAL_DIR");
    }

private:
    QByteArray m_previous;
    bool m_hadPrevious = false;
};

QString profilesToJson(const QJsonArray &profiles)
{
    return QString::fromUtf8(QJsonDocument(profiles).toJson(QJsonDocument::Compact));
}

QByteArray plexIdentityXml(const QString &version)
{
    return QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
                          "<MediaContainer size=\"1\" version=\"%1\">"
                          "<MachineIdentifier>machine-1</MachineIdentifier>"
                          "</MediaContainer>")
        .arg(version)
        .toUtf8();
}

QByteArray plexSectionsXml()
{
    return QByteArray("<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
                      "<MediaContainer size=\"3\">"
                      "<Directory key=\"5\" type=\"artist\" title=\"music\"/>"
                      "<Directory key=\"1\" type=\"movie\" title=\"movies\"/>"
                      "<Directory key=\"2\" type=\"show\" title=\"shows\"/>"
                      "</MediaContainer>");
}

QByteArray plexMoviesXml()
{
    return QByteArray(
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        "<MediaContainer size=\"2\">"
        "<Video ratingKey=\"101\" type=\"movie\" title=\"alien\" duration=\"5400000\""
        " viewOffset=\"600000\" viewCount=\"1\""
        " thumb=\"/library/metadata/101/thumb/1\">"
        "<Media><Part key=\"/library/parts/101/file.mkv\" container=\"mkv\">"
        "<Stream streamType=\"1\" codec=\"hevc\"/><Stream streamType=\"2\" codec=\"eac3\"/>"
        "</Part></Media></Video>"
        "<Video ratingKey=\"102\" type=\"episode\" title=\"pilot\" grandparentTitle=\"series\""
        " grandparentRatingKey=\"900\" grandparentThumb=\"/library/metadata/900/thumb/2\""
        " viewOffset=\"300000\" parentIndex=\"1\" index=\"2\" duration=\"1200000\">"
        "<Media><Part key=\"/library/parts/102/file.mp4\" container=\"mp4\"/>"
        "<Stream streamType=\"1\" codec=\"h264\"/><Stream streamType=\"2\" codec=\"aac\"/>"
        "</Media></Video>"
        "</MediaContainer>");
}

} // namespace

// Jellyfin 全链路回环：登录 → 用户 → 版本 → 分区 → 条目（一项）。
MockServer::Handler jellyfinOkHandler(const QString &itemId, const QString &name)
{
    return [itemId, name](const MockServer::Record &record) {
        if (record.path == QStringLiteral("/Users/AuthenticateByName"))
            return okJson(jellyfinLoginBody());
        if (record.path == QStringLiteral("/Users/Me"))
            return okJson(QJsonObject{{QStringLiteral("Id"), QStringLiteral("user-1")}});
        if (record.path == QStringLiteral("/System/Info"))
            return okJson(QJsonObject{{QStringLiteral("Version"), QStringLiteral("10.9.0")}});
        if (record.path == QStringLiteral("/Users/user-1/Views")) {
            const QJsonObject library{{QStringLiteral("Id"), QStringLiteral("lib-1")},
                                      {QStringLiteral("Name"), QStringLiteral("Movies")}};
            return okJson(QJsonObject{{QStringLiteral("Items"), QJsonArray{library}}});
        }
        if (pathOf(record).startsWith(QStringLiteral("/Users/user-1/Items"))) {
            const QJsonArray streams{
                QJsonObject{{QStringLiteral("Type"), QStringLiteral("Video")},
                            {QStringLiteral("Codec"), QStringLiteral("h264")}},
                QJsonObject{{QStringLiteral("Type"), QStringLiteral("Audio")},
                            {QStringLiteral("Codec"), QStringLiteral("aac")}}};
            const QJsonArray sources{
                QJsonObject{{QStringLiteral("Id"), QStringLiteral("src-") + itemId},
                            {QStringLiteral("Container"), QStringLiteral("mkv")},
                            {QStringLiteral("MediaStreams"), streams}}};
            const QJsonObject item{{QStringLiteral("Id"), itemId},
                                   {QStringLiteral("Name"), name},
                                   {QStringLiteral("Type"), QStringLiteral("Movie")},
                                   {QStringLiteral("RunTimeTicks"), 600000000.0},
                                   {QStringLiteral("MediaSources"), sources}};
            return okJson(QJsonObject{{QStringLiteral("Items"), QJsonArray{item}}});
        }
        return failure(404);
    };
}

class TestMediaServer : public QObject
{
    Q_OBJECT

private slots:
    // MediaServerHttp
    void httpNormalizeBase();
    void httpRequestVerbsAndHeaders();
    void httpRequestErrors();

    // JellyfinAdapter
    void jellyfinAuthenticateAndProbe();
    void jellyfinProbeFallsBackToPublic();
    void jellyfinAuthenticateFailures();
    void jellyfinApiKeyAuth();
    void jellyfinSessionIdentityAndPlaybackUrl();
    void jellyfinFetchItemsPaging();
    void jellyfinFetchItemsErrors();
    // T-37：检索元数据（类型/年份/演员/最近观看）必须从服务器字段读出来。
    void jellyfinFetchItemsMetadata();
    void jellyfinReportProgressLifecycle();
    void jellyfinReportProgressErrors();

    // PlexAdapter
    void plexCreatePin();
    void plexPollPin();
    void plexListServers();
    void plexAuthenticate();
    void plexFetchLibraries();
    void plexFetchItems();
    void plexFetchItemsErrors();
    void plexFetchItemsMetadata();
    void plexPlaybackUrlAndProgress();

    // MediaLibraryService
    void mediaServiceViewModeAndRoots();
    void mediaServiceIndexAndThumbCache();
    void mediaServiceTrimThumbCache();
    void mediaServiceTestServerConnection();
    void mediaServiceAdapterRegistry();
    void mediaServiceAggregatesSavedServers();
    void mediaServiceResolvesOnlyMatchingServerToken();
    void mediaServiceProfilesAliasAndRemoval();
    void mediaServiceAggregatesFromSavedProfiles();
    void mediaServicePlexResumeAndProgress();
    void mediaServiceUrlPlaceholdersAndGuards();
    void mediaServiceAsyncRejectsUnsupported();
    void mediaServiceSyncConnectAndAdopt();
    void mediaServiceAsyncConnect();
    void mediaServiceRestoresProfileWithoutSession();
    void mediaServicePlexPinLoginFlow();
    void mediaServiceWatchHistoryDelegation();

    // CredentialStore
    void credentialStoreRoundTrip();
    void credentialStoreValidation();
};

// ---------------------------------------------------------------- MediaServerHttp

void TestMediaServer::httpNormalizeBase()
{
    // 成功路径只保证「不写入错误」，不要求清空调用方传入的残留值。
    QString error;
    const QUrl https = http::normalizeBase(QStringLiteral("  https://media.example:8920///  "), &error);
    QVERIFY(error.isEmpty());
    QVERIFY(https.isValid());
    QCOMPARE(https.toString(), QStringLiteral("https://media.example:8920"));

    const QUrl plain = http::normalizeBase(QStringLiteral("127.0.0.1:8096"), &error);
    QCOMPARE(plain.scheme(), QStringLiteral("http"));
    QCOMPARE(plain.host(), QStringLiteral("127.0.0.1"));
    QCOMPARE(plain.port(), 8096);

    // 多级路径的尾斜杠也要去掉，避免拼接出双斜杠。
    const QUrl nested = http::normalizeBase(QStringLiteral("http://host.example/jellyfin/"), &error);
    QCOMPARE(nested.toString(), QStringLiteral("http://host.example/jellyfin"));

    const QUrl empty = http::normalizeBase(QString(), &error);
    QVERIFY(empty.isEmpty());
    QCOMPARE(error, QStringLiteral("服务器地址为空"));

    const QUrl blank = http::normalizeBase(QStringLiteral("   "), nullptr);
    QVERIFY(blank.isEmpty());

    // 只给了 scheme 没有主机名：解析失败。
    error.clear();
    const QUrl broken = http::normalizeBase(QStringLiteral("http://"), &error);
    QVERIFY(broken.isEmpty());
    QVERIFY2(error.contains(QStringLiteral("无法解析服务器地址")), qPrintable(error));
    QVERIFY(http::normalizeBase(QStringLiteral("http://"), nullptr).isEmpty());
}

void TestMediaServer::httpRequestVerbsAndHeaders()
{
    MockServer server;
    QVERIFY(server.start());
    server.setHandler([](const MockServer::Record &record) {
        if (record.verb == "DELETE")
            return okJson(QJsonObject{});
        if (record.verb == "PUT")
            return MockServer::Response{200, "put-ok", "text/plain", false};
        return okJson(QJsonObject{{QStringLiteral("verb"), QString::fromLatin1(record.verb)}});
    });

    const auto get = http::request("GET", server.base());
    QCOMPARE(get.status, 200);
    QVERIFY(get.ok());
    QVERIFY(get.error.isEmpty());
    QCOMPARE(parseJson(get.body).value(QStringLiteral("verb")).toString(),
             QStringLiteral("GET"));

    const http::Headers headers{{"X-Test", "1"}, {"Accept", "application/json"}};
    const auto post = http::request("POST", server.base(), headers, "{\"a\":1}", 5000);
    QVERIFY(post.ok());
    QCOMPARE(server.requests.last().verb, QByteArray("POST"));
    QCOMPARE(server.requests.last().headers.value("x-test"), QByteArray("1"));
    QCOMPARE(server.requests.last().body, QByteArray("{\"a\":1}"));

    const auto put = http::request("PUT", server.base(), {}, "payload");
    QVERIFY(put.ok());
    QCOMPARE(put.body, QByteArray("put-ok"));

    const auto del = http::request("DELETE", server.base());
    QVERIFY(del.ok());
    QCOMPARE(server.requests.last().verb, QByteArray("DELETE"));
}

void TestMediaServer::httpRequestErrors()
{
    MockServer server;
    QVERIFY(server.start());
    server.setHandler([](const MockServer::Record &record) {
        if (pathOf(record) == "/missing")
            return failure(404);
        return MockServer::Response{200, {}, "text/plain", true}; // 不回复，触发超时
    });

    const auto missing = http::request("GET", QUrl(server.base().toString() + "/missing"));
    QCOMPARE(missing.status, 404);
    QVERIFY(!missing.ok());
    QVERIFY(!missing.error.isEmpty());

    QElapsedTimer timer;
    timer.start();
    const auto slow = http::request("GET", QUrl(server.base().toString() + "/slow"), {}, {}, 200);
    QVERIFY2(slow.error.contains(QStringLiteral("超时")), qPrintable(slow.error));
    QCOMPARE(slow.status, 0);
    QVERIFY(timer.elapsed() < 5000);

    const auto unreachable = http::request("GET", deadUrl(), {}, {}, 2000);
    QCOMPARE(unreachable.status, 0);
    QVERIFY(!unreachable.ok());
    QVERIFY(!unreachable.error.isEmpty());
    QVERIFY(unreachable.body.isEmpty());

    const auto invalid = http::request("GET", QUrl(), {}, {}, 500);
    QCOMPARE(invalid.error, QStringLiteral("无效地址"));
}

// ---------------------------------------------------------------- JellyfinAdapter

void TestMediaServer::jellyfinAuthenticateAndProbe()
{
    MockServer server;
    QVERIFY(server.start());
    server.setHandler([](const MockServer::Record &record) {
        if (record.verb == "POST" && pathOf(record) == "/Users/AuthenticateByName")
            return okJson(jellyfinLoginBody());
        if (record.verb == "GET" && pathOf(record) == "/System/Info")
            return okJson(QJsonObject{{QStringLiteral("Version"), QStringLiteral("10.9.0")}});
        return failure(404);
    });

    JellyfinAdapter adapter(MediaServerAdapter::Kind::Jellyfin);
    const auto auth = adapter.authenticate(server.base(), QStringLiteral("alice"),
                                           QStringLiteral("pw"));
    QVERIFY2(auth.ok, qPrintable(auth.error));
    QCOMPARE(auth.userId, QStringLiteral("user-1"));
    QCOMPARE(auth.token, QStringLiteral("tok-123"));
    QCOMPARE(adapter.userId(), QStringLiteral("user-1"));
    QCOMPARE(adapter.token(), QStringLiteral("tok-123"));
    QCOMPARE(adapter.baseUrl().host(), QStringLiteral("127.0.0.1"));
    QCOMPARE(server.requests.size(), 2);

    const MockServer::Record login = server.requests.at(0);
    QCOMPARE(login.verb, QByteArray("POST"));
    QCOMPARE(pathOf(login), QStringLiteral("/Users/AuthenticateByName"));
    QCOMPARE(login.headers.value("content-type"), QByteArray("application/json"));
    QVERIFY(login.headers.value("x-emby-authorization")
                .contains("DeviceId=\"palune-desktop-1\""));
    const QJsonObject payload = parseJson(login.body);
    QCOMPARE(payload.value(QStringLiteral("Username")).toString(), QStringLiteral("alice"));
    QCOMPARE(payload.value(QStringLiteral("Pw")).toString(), QStringLiteral("pw"));

    const MockServer::Record info = server.requests.at(1);
    QCOMPARE(pathOf(info), QStringLiteral("/System/Info"));
    QCOMPARE(info.headers.value("x-emby-token"), QByteArray("tok-123"));
    QVERIFY(info.headers.value("x-emby-authorization").startsWith("MediaBrowser Client="));

    const auto caps = adapter.capabilities();
    QVERIFY(caps.auth && caps.catalog && caps.playback && caps.progress && caps.images);
    QCOMPARE(caps.serverVersion, QStringLiteral("10.9.0"));
    QCOMPARE(caps.audioCodecs.size(), 5);
    QCOMPARE(caps.subtitleFormats.size(), 3);
    QVERIFY(!caps.supportsHttps); // 回环 http
}

void TestMediaServer::jellyfinProbeFallsBackToPublic()
{
    MockServer server;
    QVERIFY(server.start());
    server.setHandler([](const MockServer::Record &record) {
        const QString path = pathOf(record);
        if (path == "/Users/AuthenticateByName")
            return okJson(jellyfinLoginBody());
        if (path == "/System/Info")
            return failure(401); // 需要更高权限，退回公共信息
        if (path == "/System/Info/Public")
            return okJson(QJsonObject{{QStringLiteral("Version"), QStringLiteral("10.8.1")}});
        return failure(404);
    });

    JellyfinAdapter adapter(MediaServerAdapter::Kind::Emby);
    const auto auth = adapter.authenticate(server.base(), QStringLiteral("u"), QStringLiteral("p"));
    QVERIFY2(auth.ok, qPrintable(auth.error));
    QCOMPARE(adapter.capabilities().serverVersion, QStringLiteral("10.8.1"));
    QCOMPARE(server.requests.size(), 3);
    QCOMPARE(pathOf(server.requests.at(2)), QStringLiteral("/System/Info/Public"));
}

void TestMediaServer::jellyfinAuthenticateFailures()
{
    MockServer server;
    QVERIFY(server.start());
    server.setHandler([](const MockServer::Record &record) {
        if (pathOf(record) == "/Users/AuthenticateByName")
            return failure(401);
        return failure(404);
    });

    JellyfinAdapter adapter(MediaServerAdapter::Kind::Jellyfin);
    const auto denied = adapter.authenticate(server.base(), QStringLiteral("u"),
                                             QStringLiteral("bad"));
    QVERIFY(!denied.ok);
    QVERIFY2(denied.error.startsWith(QStringLiteral("认证失败（HTTP 401）")),
             qPrintable(denied.error));
    QVERIFY(!denied.error.isEmpty());

    // 地址解析失败
    const auto broken = adapter.authenticate(QUrl(QStringLiteral("http://")), QStringLiteral("u"),
                                             QStringLiteral("p"));
    QVERIFY(!broken.ok);
    QVERIFY2(broken.error.contains(QStringLiteral("无法解析服务器地址")),
             qPrintable(broken.error));

    // 传输层连不上：不是认证失败
    const auto unreachable = adapter.authenticate(deadUrl(), QStringLiteral("u"),
                                                  QStringLiteral("p"));
    QVERIFY(!unreachable.ok);
    QVERIFY(!unreachable.error.isEmpty());
    QVERIFY(!unreachable.error.startsWith(QStringLiteral("认证失败")));

    // 200 但缺字段
    MockServer empty;
    QVERIFY(empty.start());
    empty.setHandler([](const MockServer::Record &) { return okJson(QJsonObject{}); });
    const auto incomplete = adapter.authenticate(empty.base(), QStringLiteral("u"),
                                                 QStringLiteral("p"));
    QVERIFY(!incomplete.ok);
    QCOMPARE(incomplete.error, QStringLiteral("认证响应缺少 AccessToken/UserId"));
}

void TestMediaServer::jellyfinApiKeyAuth()
{
    MockServer server;
    QVERIFY(server.start());
    server.setHandler([](const MockServer::Record &record) {
        const QString path = pathOf(record);
        if (path == "/Users/Me")
            return okJson(QJsonObject{{QStringLiteral("Id"), QStringLiteral("user-9")}});
        if (path == "/System/Info")
            return okJson(QJsonObject{{QStringLiteral("Version"), QStringLiteral("10.9.2")}});
        return failure(404);
    });

    JellyfinAdapter adapter(MediaServerAdapter::Kind::OtherJellyfin);
    const auto auth = adapter.authenticateWithApiKey(server.base(), QStringLiteral("  key-9  "));
    QVERIFY2(auth.ok, qPrintable(auth.error));
    QCOMPARE(auth.userId, QStringLiteral("user-9"));
    QCOMPARE(auth.token, QStringLiteral("key-9")); // 首尾空白被裁掉
    QCOMPARE(server.requests.at(0).headers.value("x-emby-token"), QByteArray("key-9"));
    QCOMPARE(adapter.capabilities().serverVersion, QStringLiteral("10.9.2"));

    const auto emptyKey = adapter.authenticateWithApiKey(server.base(), QStringLiteral("  "));
    QVERIFY(!emptyKey.ok);
    QCOMPARE(emptyKey.error, QStringLiteral("API Key 为空"));

    const auto brokenUrl = adapter.authenticateWithApiKey(QUrl(QStringLiteral("http://")),
                                                          QStringLiteral("k"));
    QVERIFY(!brokenUrl.ok);
    QVERIFY2(brokenUrl.error.contains(QStringLiteral("无法解析服务器地址")),
             qPrintable(brokenUrl.error));

    server.setHandler([](const MockServer::Record &) { return failure(403); });
    const auto forbidden = adapter.authenticateWithApiKey(server.base(), QStringLiteral("k"));
    QVERIFY(!forbidden.ok);
    QVERIFY2(forbidden.error.startsWith(QStringLiteral("认证失败（HTTP 403）")),
             qPrintable(forbidden.error));

    server.setHandler([](const MockServer::Record &) { return okJson(QJsonObject{}); });
    const auto noUser = adapter.authenticateWithApiKey(server.base(), QStringLiteral("k"));
    QVERIFY(!noUser.ok);
    QCOMPARE(noUser.error, QStringLiteral("API Key 响应缺少 UserId"));

    const auto unreachable = adapter.authenticateWithApiKey(deadUrl(), QStringLiteral("k"));
    QVERIFY(!unreachable.ok);
    QVERIFY(!unreachable.error.isEmpty());
}

void TestMediaServer::jellyfinSessionIdentityAndPlaybackUrl()
{
    const QList<QPair<MediaServerAdapter::Kind, QString>> kinds{
        {MediaServerAdapter::Kind::Jellyfin, QStringLiteral("jellyfin")},
        {MediaServerAdapter::Kind::Emby, QStringLiteral("emby")},
        {MediaServerAdapter::Kind::ZhiSpace, QStringLiteral("zhispace")},
        {MediaServerAdapter::Kind::FeiNiu, QStringLiteral("feiniu")},
        {MediaServerAdapter::Kind::OtherJellyfin, QStringLiteral("jellyfin-compat")},
        {MediaServerAdapter::Kind::Plex, QStringLiteral("plex")},
    };
    for (const auto &entry : kinds) {
        JellyfinAdapter adapter(entry.first);
        QCOMPARE(adapter.id(), entry.second);
        QCOMPARE(adapter.kind(), entry.first);
        QVERIFY(!adapter.displayName().isEmpty());
    }
    QCOMPARE(JellyfinAdapter(MediaServerAdapter::Kind::Emby).displayName(),
             QStringLiteral("Emby"));
    QCOMPARE(JellyfinAdapter(MediaServerAdapter::Kind::ZhiSpace).displayName(),
             QStringLiteral("极空间（Jellyfin 协议）"));
    QCOMPARE(JellyfinAdapter(MediaServerAdapter::Kind::FeiNiu).displayName(),
             QStringLiteral("飞牛（Jellyfin 协议）"));
    QCOMPARE(JellyfinAdapter(MediaServerAdapter::Kind::OtherJellyfin).displayName(),
             QStringLiteral("其他 Jellyfin（极空间/飞牛）"));
    QCOMPARE(JellyfinAdapter(MediaServerAdapter::Kind::Plex).displayName(),
             QStringLiteral("Jellyfin"));

    JellyfinAdapter adapter(MediaServerAdapter::Kind::Jellyfin);
    adapter.restoreSession(QUrl(QStringLiteral("https://media.example")),
                           QStringLiteral("user-1"), QStringLiteral("tok"));
    const auto caps = adapter.capabilities();
    QVERIFY(caps.auth && caps.catalog && caps.playback && caps.progress && caps.images);
    QVERIFY(caps.supportsHttps);
    QVERIFY(caps.serverVersion.isEmpty());

    // 空 token 恢复：能力全关。
    JellyfinAdapter anonymous(MediaServerAdapter::Kind::Jellyfin);
    anonymous.restoreSession(QUrl(QStringLiteral("http://media.example")), QString(), QString());
    QVERIFY(!anonymous.capabilities().auth);
    QVERIFY(!anonymous.capabilities().supportsHttps);

    MediaItem withStream;
    withStream.id = QStringLiteral("vid-1");
    withStream.streamUrl = QUrl(QStringLiteral("http://cdn.example/vid-1.m3u8"));
    PlaybackMode mode = PlaybackMode::Transcode;
    QCOMPARE(adapter.playbackUrl(withStream, &mode).toString(), withStream.streamUrl.toString());
    QCOMPARE(mode, PlaybackMode::DirectPlay);
    QCOMPARE(adapter.playbackUrl(withStream, nullptr).toString(), withStream.streamUrl.toString());

    MediaItem bare;
    bare.id = QStringLiteral("vid-2");
    const QUrl built = adapter.playbackUrl(bare, nullptr);
    QCOMPARE(built.toString(),
             QStringLiteral("https://media.example/Videos/vid-2/stream?static=true&api_key=tok"));
}

void TestMediaServer::jellyfinFetchItemsPaging()
{
    MockServer server;
    QVERIFY(server.start());
    server.setHandler([](const MockServer::Record &record) {
        if (pathOf(record) != "/Users/user-1/Items")
            return failure(404);
        const int start = queryValue(record, QStringLiteral("StartIndex")).toInt();
        QJsonArray items;
        if (start == 0) {
            items = QJsonArray{jellyfinMovieItem(),
                               QJsonObject{{QStringLiteral("Id"), QStringLiteral("series-1")},
                                           {QStringLiteral("Type"), QStringLiteral("Series")}},
                               jellyfinEpisodeItem()};
        } else {
            items = QJsonArray{jellyfinMovieItem()};
        }
        return okJson(QJsonObject{{QStringLiteral("Items"), items},
                                  {QStringLiteral("TotalRecordCount"), 3}});
    });

    JellyfinAdapter adapter(MediaServerAdapter::Kind::Jellyfin);
    adapter.restoreSession(server.base(), QStringLiteral("user-1"), QStringLiteral("tok-123"));

    const auto first = adapter.fetchItems(QString(), 0, 2);
    QVERIFY2(first.error.isEmpty(), qPrintable(first.error));
    QCOMPARE(first.items.size(), 2); // Series 被过滤掉
    QVERIFY(first.hasMore);

    const MockServer::Record request = server.requests.at(0);
    QCOMPARE(request.verb, QByteArray("GET"));
    QCOMPARE(request.headers.value("x-emby-token"), QByteArray("tok-123"));
    QCOMPARE(queryValue(request, QStringLiteral("Recursive")), QStringLiteral("true"));
    QCOMPARE(queryValue(request, QStringLiteral("IncludeItemTypes")),
             QStringLiteral("Movie,Episode"));
    QVERIFY(queryValue(request, QStringLiteral("Fields"))
                .contains(QStringLiteral("MediaSources")));
    QCOMPARE(queryValue(request, QStringLiteral("ImageTypeLimit")), QStringLiteral("1"));
    QCOMPARE(queryValue(request, QStringLiteral("EnableImageTypes")), QStringLiteral("Primary"));
    QCOMPARE(queryValue(request, QStringLiteral("SortBy")), QStringLiteral("SortName"));
    QCOMPARE(queryValue(request, QStringLiteral("SortOrder")), QStringLiteral("Ascending"));
    QCOMPARE(queryValue(request, QStringLiteral("Limit")), QStringLiteral("2"));
    QCOMPARE(queryValue(request, QStringLiteral("StartIndex")), QStringLiteral("0"));
    QVERIFY(!QUrlQuery(queryOf(request)).hasQueryItem(QStringLiteral("ParentId")));

    const MediaItem movie = first.items.at(0);
    QCOMPARE(movie.id, QStringLiteral("movie-1"));
    QCOMPARE(movie.name, QStringLiteral("迷宫"));
    QCOMPARE(movie.type, QStringLiteral("movie"));
    QVERIFY(movie.libraryId.isEmpty());
    QCOMPARE(movie.container, QStringLiteral("mkv"));
    QCOMPARE(movie.videoCodec, QStringLiteral("h264"));
    QCOMPARE(movie.audioCodec, QStringLiteral("aac"));
    QCOMPARE(movie.durationSeconds, 7200.0);
    QCOMPARE(movie.season, 0);
    QVERIFY(movie.directPlayable);
    QVERIFY(movie.posterUrl.toString().contains(
        QStringLiteral("/Items/movie-1/Images/Primary")));
    QVERIFY(movie.posterUrl.toString().contains(QStringLiteral("maxHeight=480")));
    QVERIFY(movie.streamUrl.toString().contains(QStringLiteral("/Videos/movie-1/stream")));
    QVERIFY(movie.streamUrl.toString().contains(QStringLiteral("api_key=tok-123")));
    QVERIFY(movie.streamUrl.toString().contains(QStringLiteral("MediaSourceId=src-1")));

    const MediaItem episode = first.items.at(1);
    QCOMPARE(episode.id, QStringLiteral("ep-1"));
    QCOMPARE(episode.type, QStringLiteral("episode"));
    QCOMPARE(episode.seriesName, QStringLiteral("长剧"));
    QCOMPARE(episode.season, 2);
    QCOMPARE(episode.episode, 3);
    QCOMPARE(episode.durationSeconds, 1.5);
    QVERIFY(episode.container.isEmpty());
    QVERIFY(episode.videoCodec.isEmpty());
    QVERIFY(!episode.streamUrl.toString().contains(QStringLiteral("MediaSourceId=src")));

    const auto second = adapter.fetchItems(QString(), 2, 2);
    QCOMPARE(second.items.size(), 1);
    QVERIFY(!second.hasMore);

    // 指定库：带 ParentId；limit 0 抬到 1，负 offset 归零。
    server.requests.clear();
    const auto library = adapter.fetchItems(QStringLiteral("lib-1"), 0, 5);
    QCOMPARE(library.items.at(0).libraryId, QStringLiteral("lib-1"));
    QCOMPARE(queryValue(server.requests.at(0), QStringLiteral("ParentId")),
             QStringLiteral("lib-1"));
    QCOMPARE(queryValue(server.requests.at(0), QStringLiteral("Limit")), QStringLiteral("5"));

    server.requests.clear();
    adapter.fetchItems(QString(), -5, 0);
    QCOMPARE(queryValue(server.requests.at(0), QStringLiteral("StartIndex")),
             QStringLiteral("0"));
    QCOMPARE(queryValue(server.requests.at(0), QStringLiteral("Limit")), QStringLiteral("1"));
}

void TestMediaServer::jellyfinFetchItemsErrors()
{
    JellyfinAdapter adapter(MediaServerAdapter::Kind::Jellyfin);
    // 未登录
    const auto anonymous = adapter.fetchItems(QString(), 0, 10);
    QVERIFY(anonymous.items.isEmpty());
    QCOMPARE(anonymous.error, QStringLiteral("尚未登录"));

    MockServer server;
    QVERIFY(server.start());
    server.setHandler([](const MockServer::Record &) { return failure(500); });
    adapter.restoreSession(server.base(), QStringLiteral("user-1"), QStringLiteral("tok"));
    const auto failed = adapter.fetchItems(QString(), 0, 10);
    QVERIFY(failed.items.isEmpty());
    QVERIFY2(!failed.error.isEmpty(), "500 应产生错误信息");

    adapter.restoreSession(deadUrl(), QStringLiteral("user-1"), QStringLiteral("tok"));
    const auto unreachable = adapter.fetchItems(QString(), 0, 10);
    QVERIFY(unreachable.items.isEmpty());
    QVERIFY(!unreachable.error.isEmpty());
}

// T-37：库内检索要按类型/年份/演员筛，还要按「最近观看」排序。
// 这几项只能从服务器字段读：Genres / ProductionYear / People / UserData.LastPlayedDate。
void TestMediaServer::jellyfinFetchItemsMetadata()
{
    MockServer server;
    QVERIFY(server.start());
    server.setHandler([](const MockServer::Record &record) {
        if (pathOf(record) != "/Users/user-1/Items")
            return failure(404);
        QJsonObject movie = jellyfinMovieItem();
        movie.insert(QStringLiteral("Genres"),
                     QJsonArray{QStringLiteral("动画"), QStringLiteral("科幻")});
        movie.insert(QStringLiteral("ProductionYear"), 2024);
        movie.insert(QStringLiteral("People"),
                     QJsonArray{
                         QJsonObject{{QStringLiteral("Name"), QStringLiteral("张三")},
                                     {QStringLiteral("Type"), QStringLiteral("Actor")}},
                         QJsonObject{{QStringLiteral("Name"), QStringLiteral("李四")},
                                     {QStringLiteral("Type"), QStringLiteral("Actor")}},
                         QJsonObject{{QStringLiteral("Name"), QStringLiteral("导演甲")},
                                     {QStringLiteral("Type"), QStringLiteral("Director")}},
                     });
        // .NET 的时间带 7 位小数秒，Qt 的 ISODateWithMs 只认 3 位——必须自己截。
        movie.insert(QStringLiteral("UserData"),
                     QJsonObject{{QStringLiteral("Played"), false},
                                 {QStringLiteral("PlaybackPositionTicks"), 6000000.0},
                                 {QStringLiteral("LastPlayedDate"),
                                  QStringLiteral("2026-12-26T10:00:00.1234567Z")}});
        return okJson(QJsonObject{{QStringLiteral("Items"), QJsonArray{movie}},
                                  {QStringLiteral("TotalRecordCount"), 1}});
    });

    JellyfinAdapter adapter(MediaServerAdapter::Kind::Jellyfin);
    adapter.restoreSession(server.base(), QStringLiteral("user-1"), QStringLiteral("tok-123"));
    const auto page = adapter.fetchItems(QString(), 0, 10);
    QVERIFY2(page.error.isEmpty(), qPrintable(page.error));
    QCOMPARE(page.items.size(), 1);

    // 不请求这几列，服务器就不会把它们放回来——请求参数本身就是判据。
    const QString fields = queryValue(server.requests.at(0), QStringLiteral("Fields"));
    QVERIFY2(fields.contains(QStringLiteral("Genres")), qPrintable(fields));
    QVERIFY2(fields.contains(QStringLiteral("ProductionYear")), qPrintable(fields));
    QVERIFY2(fields.contains(QStringLiteral("People")), qPrintable(fields));

    const MediaItem movie = page.items.at(0);
    QCOMPARE(movie.genres, QStringList({QStringLiteral("动画"), QStringLiteral("科幻")}));
    QCOMPARE(movie.year, 2024);
    // 只收演员：导演不能混进「演员」筛选里。
    QCOMPARE(movie.actors, QStringList({QStringLiteral("张三"), QStringLiteral("李四")}));
    const QDateTime expected(QDate(2026, 12, 26), QTime(10, 0, 0, 123), Qt::UTC);
    QCOMPARE(movie.lastPlayedMs, expected.toMSecsSinceEpoch());
    QCOMPARE(movie.resumeSeconds, 0.6); // PlaybackPositionTicks 6000000 = 0.6s

    // 服务器没给这几项时留空/0，不能凭文件名猜。
    server.setHandler([](const MockServer::Record &) {
        return okJson(QJsonObject{{QStringLiteral("Items"),
                                   QJsonArray{jellyfinMovieItem()}},
                                  {QStringLiteral("TotalRecordCount"), 1}});
    });
    const auto bare = adapter.fetchItems(QString(), 0, 10);
    QCOMPARE(bare.items.size(), 1);
    QVERIFY(bare.items.at(0).genres.isEmpty());
    QCOMPARE(bare.items.at(0).year, 0);
    QVERIFY(bare.items.at(0).actors.isEmpty());
    QCOMPARE(bare.items.at(0).lastPlayedMs, qint64{0});
}

void TestMediaServer::jellyfinReportProgressLifecycle()
{
    MockServer server;
    QVERIFY(server.start());
    server.setHandler([](const MockServer::Record &) { return okJson(QJsonObject{}); });

    JellyfinAdapter adapter(MediaServerAdapter::Kind::Jellyfin);
    MediaItem item;
    item.id = QStringLiteral("movie-1");
    UserState state;
    state.itemId = item.id;
    state.positionSeconds = 60.0;

    // 未登录
    QCOMPARE(adapter.reportProgress(QStringLiteral("s1"), item, state).error,
             QStringLiteral("尚未登录"));

    adapter.restoreSession(server.base(), QStringLiteral("user-1"), QStringLiteral("tok-123"));

    // 首次进度：先补 start，再报 progress
    const auto first = adapter.reportProgress(QStringLiteral("sess-1"), item, state);
    QVERIFY2(first.ok, qPrintable(first.error));
    QCOMPARE(server.requests.size(), 2);
    QCOMPARE(pathOf(server.requests.at(0)), QStringLiteral("/Sessions/Playing"));
    QCOMPARE(pathOf(server.requests.at(1)), QStringLiteral("/Sessions/Playing/Progress"));

    const MockServer::Record startRequest = server.requests.at(0);
    QCOMPARE(startRequest.verb, QByteArray("POST"));
    QCOMPARE(startRequest.headers.value("content-type"), QByteArray("application/json"));
    QCOMPARE(startRequest.headers.value("x-emby-token"), QByteArray("tok-123"));
    QVERIFY(!startRequest.headers.value("x-emby-authorization").isEmpty());
    const QJsonObject startPayload = parseJson(startRequest.body);
    QCOMPARE(startPayload.value(QStringLiteral("EventName")).toString(),
             QStringLiteral("playbackstart"));
    QCOMPARE(startPayload.value(QStringLiteral("PlaySessionId")).toString(),
             QStringLiteral("sess-1"));
    QCOMPARE(startPayload.value(QStringLiteral("PositionTicks")).toDouble(), 600000000.0);

    const QJsonObject progressPayload = parseJson(server.requests.at(1).body);
    QCOMPARE(progressPayload.value(QStringLiteral("EventName")).toString(),
             QStringLiteral("timeupdate"));
    QCOMPARE(progressPayload.value(QStringLiteral("ItemId")).toString(),
             QStringLiteral("movie-1"));
    QCOMPARE(progressPayload.value(QStringLiteral("PlayMethod")).toString(),
             QStringLiteral("DirectPlay"));
    QVERIFY(progressPayload.value(QStringLiteral("CanSeek")).toBool());
    QVERIFY(!progressPayload.value(QStringLiteral("IsPaused")).toBool());
    QVERIFY(!progressPayload.value(QStringLiteral("IsMuted")).toBool());

    // 同一会话的后续进度：不再补 start
    server.requests.clear();
    QVERIFY(adapter.reportProgress(QStringLiteral("sess-1"), item, state).ok);
    QCOMPARE(server.requests.size(), 1);
    QCOMPARE(pathOf(server.requests.at(0)), QStringLiteral("/Sessions/Playing/Progress"));

    // 停止：走 /Sessions/Playing/Stopped，并从会话集合移除
    server.requests.clear();
    state.played = true;
    QVERIFY(adapter.reportProgress(QStringLiteral("sess-1"), item, state).ok);
    QCOMPARE(server.requests.size(), 1);
    QCOMPARE(pathOf(server.requests.at(0)), QStringLiteral("/Sessions/Playing/Stopped"));
    QCOMPARE(parseJson(server.requests.at(0).body).value(QStringLiteral("EventName")).toString(),
             QStringLiteral("stop"));

    // 停止后再次上报：start 需要重新发送
    server.requests.clear();
    state.played = false;
    QVERIFY(adapter.reportProgress(QStringLiteral("sess-1"), item, state).ok);
    QCOMPARE(server.requests.size(), 2);

    // 负数位置按 0 处理
    server.requests.clear();
    UserState negative;
    negative.positionSeconds = -12.5;
    QVERIFY(adapter.reportProgress(QStringLiteral("sess-2"), item, negative).ok);
    QCOMPARE(server.requests.size(), 2);
    QCOMPARE(parseJson(server.requests.at(1).body)
                 .value(QStringLiteral("PositionTicks")).toDouble(),
             0.0);
}

void TestMediaServer::jellyfinReportProgressErrors()
{
    MockServer server;
    QVERIFY(server.start());
    server.setHandler([](const MockServer::Record &record) {
        if (pathOf(record) == "/Sessions/Playing")
            return failure(500);
        return okJson(QJsonObject{});
    });

    JellyfinAdapter adapter(MediaServerAdapter::Kind::Jellyfin);
    adapter.restoreSession(server.base(), QStringLiteral("user-1"), QStringLiteral("tok"));
    MediaItem item;
    item.id = QStringLiteral("movie-1");
    UserState state;
    state.positionSeconds = 10.0;

    const auto startFailed = adapter.reportProgress(QStringLiteral("s1"), item, state);
    QVERIFY(!startFailed.ok);
    QVERIFY(!startFailed.error.isEmpty());
    QCOMPARE(server.requests.size(), 1); // 没有继续发 progress

    server.setHandler([](const MockServer::Record &record) {
        if (pathOf(record) == "/Sessions/Playing/Progress")
            return failure(500);
        return okJson(QJsonObject{});
    });
    const auto progressFailed = adapter.reportProgress(QStringLiteral("s2"), item, state);
    QVERIFY(!progressFailed.ok);
    QVERIFY(!progressFailed.error.isEmpty());

    // 传输层失败：错误来自网络层
    adapter.restoreSession(deadUrl(), QStringLiteral("user-1"), QStringLiteral("tok"));
    const auto unreachable = adapter.reportProgress(QStringLiteral("s3"), item, state);
    QVERIFY(!unreachable.ok);
    QVERIFY(!unreachable.error.isEmpty());
}

// ---------------------------------------------------------------- PlexAdapter

// 注：PlexAdapter 的 PIN / 资源发现固定访问 plex.tv，测试通过 PALUNE_PLEX_TV_BASE
// 注入本机回环 mock（PlexAdapter.cpp 中的唯一注入点，未设置时行为不变）。
void TestMediaServer::plexCreatePin()
{
    MockServer server;
    QVERIFY(server.start());
    PlexTvOverride env(server.base());
    server.setHandler([](const MockServer::Record &record) {
        if (record.verb == "POST" && pathOf(record) == "/api/v2/pins")
            return okJson(QJsonObject{{QStringLiteral("id"), 77},
                                      {QStringLiteral("code"), QStringLiteral("c0de")}});
        return failure(404);
    });

    PlexAdapter adapter;
    const auto pin = adapter.createPin();
    QVERIFY2(pin.ok, qPrintable(pin.error));
    QCOMPARE(pin.id, qint64{77});
    QCOMPARE(pin.code, QStringLiteral("c0de"));
    QVERIFY(pin.authUrl.startsWith(QStringLiteral("https://app.plex.tv/auth#?")));
    QVERIFY(pin.authUrl.contains(QStringLiteral("clientID=palune-desktop-1")));
    QVERIFY(pin.authUrl.contains(QStringLiteral("code=c0de")));

    const MockServer::Record record = server.requests.at(0);
    QCOMPARE(record.verb, QByteArray("POST"));
    QCOMPARE(queryValue(record, QStringLiteral("strong")), QStringLiteral("true"));
    QCOMPARE(record.headers.value("x-plex-product"), QByteArray("Palune"));
    QCOMPARE(record.headers.value("x-plex-version"), QByteArray("1.0.0"));
    QCOMPARE(record.headers.value("x-plex-client-identifier"), QByteArray("palune-desktop-1"));
    QCOMPARE(record.headers.value("x-plex-platform"), QByteArray("Windows"));
    QCOMPARE(record.headers.value("accept"), QByteArray("application/json"));

    server.setHandler([](const MockServer::Record &) { return failure(500); });
    const auto denied = adapter.createPin();
    QVERIFY(!denied.ok);
    QVERIFY(!denied.error.isEmpty());
    QVERIFY(denied.authUrl.isEmpty());

    server.setHandler([](const MockServer::Record &) { return okJson(QJsonObject{}); });
    const auto incomplete = adapter.createPin();
    QVERIFY(!incomplete.ok);
    QCOMPARE(incomplete.error, QStringLiteral("PIN 响应缺少 id/code"));

    PlexTvOverride dead(deadUrl());
    const auto unreachable = adapter.createPin();
    QVERIFY(!unreachable.ok);
    QVERIFY(!unreachable.error.isEmpty());
    QVERIFY(!unreachable.error.startsWith(QStringLiteral("创建 PIN 失败")));
}

void TestMediaServer::plexPollPin()
{
    MockServer server;
    QVERIFY(server.start());
    PlexTvOverride env(server.base());
    server.setHandler([](const MockServer::Record &record) {
        if (pathOf(record) == "/api/v2/pins/77")
            return okJson(QJsonObject{{QStringLiteral("authToken"),
                                       QStringLiteral("plex-token")}});
        return failure(404);
    });

    PlexAdapter adapter;
    QString error;
    const QString token = adapter.pollPin(77, QStringLiteral("c0de"), &error);
    QCOMPARE(token, QStringLiteral("plex-token"));
    QVERIFY(error.isEmpty());
    QCOMPARE(pathOf(server.requests.at(0)), QStringLiteral("/api/v2/pins/77"));
    QCOMPARE(queryValue(server.requests.at(0), QStringLiteral("X-Plex-Token")),
             QStringLiteral("c0de"));
    QCOMPARE(server.requests.at(0).headers.value("x-plex-product"), QByteArray("Palune"));

    // 还没在浏览器授权
    server.setHandler([](const MockServer::Record &) { return okJson(QJsonObject{}); });
    error.clear();
    QVERIFY(adapter.pollPin(77, QStringLiteral("c0de"), &error).isEmpty());
    QCOMPARE(error, QStringLiteral("尚未在浏览器完成授权"));

    // error 为空指针时不崩溃
    QVERIFY(adapter.pollPin(77, QStringLiteral("c0de"), nullptr).isEmpty());

    server.setHandler([](const MockServer::Record &) { return failure(500); });
    error.clear();
    QVERIFY(adapter.pollPin(77, QStringLiteral("c0de"), &error).isEmpty());
    QVERIFY(!error.isEmpty());

    PlexTvOverride dead(deadUrl());
    error.clear();
    QVERIFY(adapter.pollPin(77, QStringLiteral("c0de"), &error).isEmpty());
    QVERIFY(!error.isEmpty());
}

void TestMediaServer::plexListServers()
{
    MockServer server;
    QVERIFY(server.start());
    PlexTvOverride env(server.base());
    server.setHandler([](const MockServer::Record &record) {
        if (pathOf(record) != "/api/v2/resources")
            return failure(404);
        return okJson(QJsonArray{
            QJsonObject{
                {QStringLiteral("provides"), QStringLiteral("server")},
                {QStringLiteral("name"), QStringLiteral("home")},
                {QStringLiteral("clientIdentifier"), QStringLiteral("cid-1")},
                {QStringLiteral("connections"),
                 QJsonArray{
                     QJsonObject{{QStringLiteral("uri"), QStringLiteral("http://192.168.1.5:32400")},
                                 {QStringLiteral("local"), true}},
                     QJsonObject{{QStringLiteral("uri"), QStringLiteral("https://relay:443")},
                                 {QStringLiteral("local"), false}}}}},
            QJsonObject{{QStringLiteral("provides"), QStringLiteral("client")},
                        {QStringLiteral("name"), QStringLiteral("player")}},
            QJsonObject{
                {QStringLiteral("provides"), QStringLiteral("server")},
                {QStringLiteral("name"), QStringLiteral("remote")},
                {QStringLiteral("clientIdentifier"), QStringLiteral("cid-2")},
                {QStringLiteral("accessToken"), QStringLiteral("own-token")},
                {QStringLiteral("connections"),
                 QJsonArray{QJsonObject{
                     {QStringLiteral("uri"), QStringLiteral("https://remote:32400")},
                     {QStringLiteral("local"), false}}}}},
            QJsonObject{{QStringLiteral("provides"), QStringLiteral("server")},
                        {QStringLiteral("name"), QStringLiteral("no-connection")}},
            QJsonObject{
                {QStringLiteral("provides"), QStringLiteral("server")},
                {QStringLiteral("connections"),
                 QJsonArray{QJsonObject{{QStringLiteral("uri"), QString()},
                                        {QStringLiteral("local"), true}}}}},
        });
    });

    PlexAdapter adapter;
    QString error;
    const auto resources = adapter.listServers(QStringLiteral("account-token"), &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(resources.size(), 2);

    // 直连优先，中继在后；没有独立 accessToken 时复用账号 token
    QCOMPARE(resources.at(0).name, QStringLiteral("home"));
    QCOMPARE(resources.at(0).clientIdentifier, QStringLiteral("cid-1"));
    QCOMPARE(resources.at(0).accessToken, QStringLiteral("account-token"));
    QCOMPARE(resources.at(0).uris.size(), 2);
    QCOMPARE(resources.at(0).uris.at(0), QStringLiteral("http://192.168.1.5:32400"));
    QCOMPARE(resources.at(0).uris.at(1), QStringLiteral("https://relay:443"));
    QVERIFY(!resources.at(0).remoteOnly);

    QCOMPARE(resources.at(1).name, QStringLiteral("remote"));
    QCOMPARE(resources.at(1).accessToken, QStringLiteral("own-token"));
    QVERIFY(resources.at(1).remoteOnly);

    const MockServer::Record request = server.requests.at(0);
    QCOMPARE(queryValue(request, QStringLiteral("includeHttps")), QStringLiteral("1"));
    QCOMPARE(queryValue(request, QStringLiteral("includeRelay")), QStringLiteral("1"));
    QCOMPARE(request.headers.value("x-plex-token"), QByteArray("account-token"));

    server.setHandler([](const MockServer::Record &) { return failure(500); });
    error.clear();
    QVERIFY(adapter.listServers(QStringLiteral("t"), &error).isEmpty());
    QVERIFY(!error.isEmpty());
    // 不传 error 也要安全
    QVERIFY(adapter.listServers(QStringLiteral("t"), nullptr).isEmpty());

    PlexTvOverride dead(deadUrl());
    error.clear();
    QVERIFY(adapter.listServers(QStringLiteral("t"), &error).isEmpty());
    QVERIFY(!error.isEmpty());
}

void TestMediaServer::plexAuthenticate()
{
    MockServer server;
    QVERIFY(server.start());
    server.setHandler([](const MockServer::Record &record) {
        if (pathOf(record) == "/identity")
            return okXml(plexIdentityXml(QStringLiteral("1.40.2")));
        return failure(404);
    });

    PlexAdapter adapter;
    const auto auth = adapter.authenticate(server.base(), QStringLiteral("ignored"),
                                           QStringLiteral("tok-plex"));
    QVERIFY2(auth.ok, qPrintable(auth.error));
    QCOMPARE(auth.token, QStringLiteral("tok-plex"));
    QCOMPARE(auth.userId, QStringLiteral("127.0.0.1"));
    QCOMPARE(server.requests.at(0).headers.value("x-plex-token"), QByteArray("tok-plex"));

    const auto caps = adapter.capabilities();
    QVERIFY(caps.auth && caps.catalog && caps.playback && caps.progress && caps.images);
    QCOMPARE(caps.serverVersion, QStringLiteral("1.40.2"));
    QVERIFY(!caps.supportsHttps);

    const auto noToken = adapter.authenticate(server.base(), QString(), QStringLiteral("  "));
    QVERIFY(!noToken.ok);
    QVERIFY2(noToken.error.contains(QStringLiteral("X-Plex-Token")), qPrintable(noToken.error));

    const auto broken = adapter.authenticate(QUrl(QStringLiteral("http://")), QString(),
                                             QStringLiteral("tok"));
    QVERIFY(!broken.ok);
    QVERIFY2(broken.error.contains(QStringLiteral("无法解析服务器地址")),
             qPrintable(broken.error));

    server.setHandler([](const MockServer::Record &) { return failure(401); });
    const auto denied = adapter.authenticate(server.base(), QString(), QStringLiteral("bad"));
    QVERIFY(!denied.ok);
    QVERIFY(!denied.error.isEmpty());

    const auto unreachable = adapter.authenticate(deadUrl(), QString(),
                                                  QStringLiteral("tok"));
    QVERIFY(!unreachable.ok);
    QVERIFY(!unreachable.error.isEmpty());
    QVERIFY(!unreachable.error.startsWith(QStringLiteral("连接 Plex 服务器失败")));
}

void TestMediaServer::plexFetchLibraries()
{
    PlexAdapter adapter;
    QVERIFY(adapter.fetchLibraries().isEmpty()); // 未登录不发请求

    MockServer server;
    QVERIFY(server.start());
    server.setHandler([](const MockServer::Record &record) {
        const QString path = pathOf(record);
        if (path == "/library/sections")
            return okXml(plexSectionsXml());
        if (path == "/library/sections/1/all")
            return okXml(plexMoviesXml());
        return failure(404);
    });
    adapter.restoreSession(server.base(), QStringLiteral("tok"));

    const auto libraries = adapter.fetchLibraries();
    QCOMPARE(libraries.size(), 2); // 音乐分区被过滤
    QCOMPARE(libraries.at(0).id, QStringLiteral("1"));
    QCOMPARE(libraries.at(0).name, QStringLiteral("movies"));
    QCOMPARE(libraries.at(1).id, QStringLiteral("2"));
    QCOMPARE(libraries.at(1).name, QStringLiteral("shows"));

    // fetchLibraries 已缓存首个分区：随后拉全部条目不再重复请求分区列表。
    const auto page = adapter.fetchItems(QString(), 0, 10);
    QVERIFY2(page.error.isEmpty(), qPrintable(page.error));
    QCOMPARE(page.items.size(), 2);
    int sectionsRequests = 0;
    for (const auto &record : server.requests) {
        if (pathOf(record) == "/library/sections")
            ++sectionsRequests;
    }
    QCOMPARE(sectionsRequests, 1);
    QCOMPARE(pathOf(server.requests.last()), QStringLiteral("/library/sections/1/all"));
}

void TestMediaServer::plexFetchItems()
{
    MockServer server;
    QVERIFY(server.start());
    server.setHandler([](const MockServer::Record &record) {
        const QString path = pathOf(record);
        if (path == "/library/sections")
            return okXml(plexSectionsXml());
        if (path == "/library/sections/1/all")
            return okXml(plexMoviesXml());
        if (path == "/library/sections/9/all") {
            return okXml(QByteArray("<?xml version=\"1.0\"?>"
                                    "<MediaContainer size=\"1\">"
                                    "<Video ratingKey=\"900\" type=\"movie\" title=\"other\"/>"
                                    "</MediaContainer>"));
        }
        return failure(404);
    });

    PlexAdapter adapter;
    adapter.restoreSession(server.base(), QStringLiteral("tok"));
    const auto page = adapter.fetchItems(QString(), 0, 10);
    QVERIFY2(page.error.isEmpty(), qPrintable(page.error));
    QCOMPARE(page.items.size(), 2);
    QVERIFY(!page.hasMore);
    QCOMPARE(server.requests.size(), 2);
    QCOMPARE(server.requests.at(0).headers.value("x-plex-token"), QByteArray("tok"));

    const MediaItem movie = page.items.at(0);
    QCOMPARE(movie.id, QStringLiteral("101"));
    QCOMPARE(movie.libraryId, QStringLiteral("1")); // 自动选中第一个 movie 分区
    QCOMPARE(movie.name, QStringLiteral("alien"));
    QCOMPARE(movie.type, QStringLiteral("movie"));
    QCOMPARE(movie.season, 0);
    QCOMPARE(movie.episode, 0);
    QCOMPARE(movie.durationSeconds, 5400.0);
    QCOMPARE(movie.resumeSeconds, 600.0);
    QVERIFY(movie.played); // viewCount > 0
    QVERIFY(movie.seriesId.isEmpty());
    QCOMPARE(movie.container, QStringLiteral("mkv"));
    QCOMPARE(movie.videoCodec, QStringLiteral("hevc"));
    QCOMPARE(movie.audioCodec, QStringLiteral("eac3"));
    QVERIFY(movie.directPlayable);
    QCOMPARE(movie.posterUrl.toString(),
             server.base().toString()
                 + QStringLiteral("/library/metadata/101/thumb/1?X-Plex-Token=tok"));
    QCOMPARE(movie.streamUrl.toString(),
             server.base().toString()
                 + QStringLiteral("/library/parts/101/file.mkv?download=1&X-Plex-Token=tok"));

    const MediaItem episode = page.items.at(1);
    QCOMPARE(episode.id, QStringLiteral("102"));
    QCOMPARE(episode.type, QStringLiteral("episode"));
    QCOMPARE(episode.seriesName, QStringLiteral("series"));
    QCOMPARE(episode.seriesId, QStringLiteral("900"));
    QCOMPARE(episode.season, 1);
    QCOMPARE(episode.episode, 2);
    QCOMPARE(episode.durationSeconds, 1200.0);
    QCOMPARE(episode.resumeSeconds, 300.0);
    QVERIFY(!episode.played);
    // 剧集用所属剧的主图（grandparentThumb），不是单集截图。
    QCOMPARE(episode.posterUrl.toString(),
             server.base().toString()
                 + QStringLiteral("/library/metadata/900/thumb/2?X-Plex-Token=tok"));
    QCOMPARE(episode.container, QStringLiteral("mp4"));
    QCOMPARE(episode.videoCodec, QStringLiteral("h264"));
    QCOMPARE(episode.audioCodec, QStringLiteral("aac"));

    // 分页：offset/limit 只切已解析的全集
    const auto second = adapter.fetchItems(QString(), 1, 1);
    QCOMPARE(second.items.size(), 1);
    QCOMPARE(second.items.at(0).id, QStringLiteral("102"));
    QVERIFY(!second.hasMore);

    const auto head = adapter.fetchItems(QString(), 0, 1);
    QCOMPARE(head.items.size(), 1);
    QVERIFY(head.hasMore);
    QCOMPARE(head.items.at(0).id, QStringLiteral("101"));

    // 分区已缓存：libraryId 为空时不再重复请求 /library/sections
    int sectionsRequests = 0;
    for (const auto &record : server.requests) {
        if (pathOf(record) == "/library/sections")
            ++sectionsRequests;
    }
    QCOMPARE(sectionsRequests, 1);

    // 指定分区：重新取分区并沿用传入的 key
    const auto other = adapter.fetchItems(QStringLiteral("9"), 0, 10);
    QCOMPARE(other.items.size(), 1);
    QCOMPARE(other.items.at(0).id, QStringLiteral("900"));
    QCOMPARE(pathOf(server.requests.last()), QStringLiteral("/library/sections/9/all"));
}

// Plex 的同一组元数据走 XML：year / lastViewedAt 是属性，Genre / Role 是子元素。
void TestMediaServer::plexFetchItemsMetadata()
{
    MockServer server;
    QVERIFY(server.start());
    server.setHandler([](const MockServer::Record &record) {
        const QString path = pathOf(record);
        if (path == "/library/sections")
            return okXml(plexSectionsXml());
        if (path == "/library/sections/1/all") {
            return okXml(QByteArray("<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
                                    "<MediaContainer size=\"1\">"
                                    "<Video ratingKey=\"201\" type=\"movie\" title=\"元数据\""
                                    " year=\"2024\" lastViewedAt=\"1766743200\""
                                    " duration=\"600000\" viewOffset=\"0\">"
                                    "<Media><Part key=\"/library/parts/201/file.mkv\""
                                    " container=\"mkv\"/></Media>"
                                    "<Genre tag=\"动画\"/><Genre tag=\"科幻\"/>"
                                    "<Role tag=\"张三\"/><Role tag=\"李四\"/>"
                                    "<Role tag=\"王五\"/><Role tag=\"赵六\"/>"
                                    "<Director tag=\"导演甲\"/>"
                                    "</Video></MediaContainer>"));
        }
        return failure(404);
    });

    PlexAdapter adapter;
    adapter.restoreSession(server.base(), QStringLiteral("tok"));
    const auto page = adapter.fetchItems(QString(), 0, 10);
    QVERIFY2(page.error.isEmpty(), qPrintable(page.error));
    QCOMPARE(page.items.size(), 1);

    const MediaItem movie = page.items.at(0);
    QCOMPARE(movie.year, 2024);
    QCOMPARE(movie.genres, QStringList({QStringLiteral("动画"), QStringLiteral("科幻")}));
    // 演员只取前三位：列表里塞满配角等于没有筛选。
    QCOMPARE(movie.actors.size(), 3);
    QCOMPARE(movie.actors.at(0), QStringLiteral("张三"));
    QCOMPARE(movie.actors.at(1), QStringLiteral("李四"));
    QCOMPARE(movie.actors.at(2), QStringLiteral("王五"));
    QCOMPARE(movie.lastPlayedMs, qint64{1766743200} * 1000);
}

void TestMediaServer::plexFetchItemsErrors()
{
    PlexAdapter adapter;
    const auto anonymous = adapter.fetchItems(QString(), 0, 10);
    QCOMPARE(anonymous.error, QStringLiteral("尚未登录"));
    QVERIFY(anonymous.items.isEmpty());

    MockServer server;
    QVERIFY(server.start());
    adapter.restoreSession(server.base(), QStringLiteral("tok"));

    server.setHandler([](const MockServer::Record &) { return failure(500); });
    const auto sectionsFailed = adapter.fetchItems(QString(), 0, 10);
    QVERIFY(!sectionsFailed.error.isEmpty());
    QVERIFY(sectionsFailed.items.isEmpty());

    server.setHandler([](const MockServer::Record &) {
        return okXml(QByteArray("<?xml version=\"1.0\"?><MediaContainer size=\"1\">"
                                "<Directory key=\"5\" type=\"artist\" title=\"music\"/>"
                                "</MediaContainer>"));
    });
    const auto noSection = adapter.fetchItems(QString(), 0, 10);
    QCOMPARE(noSection.error, QStringLiteral("该 Plex 服务器没有电影/剧集分区"));

    server.setHandler([](const MockServer::Record &record) {
        if (pathOf(record) == "/library/sections")
            return okXml(plexSectionsXml());
        return failure(500);
    });
    const auto allFailed = adapter.fetchItems(QString(), 0, 10);
    QVERIFY(!allFailed.error.isEmpty());
    QVERIFY(allFailed.items.isEmpty());

    adapter.restoreSession(deadUrl(), QStringLiteral("tok"));
    const auto unreachable = adapter.fetchItems(QString(), 0, 10);
    QVERIFY(!unreachable.error.isEmpty());
    QVERIFY(unreachable.items.isEmpty());
}

void TestMediaServer::plexPlaybackUrlAndProgress()
{
    PlexAdapter adapter;
    MediaItem item;
    item.id = QStringLiteral("101");
    item.durationSeconds = 5400.0;

    PlaybackMode mode = PlaybackMode::Transcode;
    QVERIFY(adapter.playbackUrl(item, &mode).isEmpty());
    QCOMPARE(mode, PlaybackMode::DirectPlay);

    item.streamUrl = QUrl(QStringLiteral("http://plex.example/parts/101.mkv"));
    QCOMPARE(adapter.playbackUrl(item, &mode).toString(), item.streamUrl.toString());

    UserState state;
    state.itemId = item.id;
    state.positionSeconds = 60.0;
    QCOMPARE(adapter.reportProgress(QStringLiteral("s1"), item, state).error,
             QStringLiteral("尚未登录"));

    MockServer server;
    QVERIFY(server.start());
    server.setHandler([](const MockServer::Record &) { return okJson(QJsonObject{}); });
    adapter.restoreSession(server.base(), QStringLiteral("tok"));

    const auto progress = adapter.reportProgress(QStringLiteral("s1"), item, state);
    QVERIFY2(progress.ok, qPrintable(progress.error));
    QCOMPARE(server.requests.size(), 1);
    const MockServer::Record timeline = server.requests.at(0);
    QCOMPARE(timeline.verb, QByteArray("GET"));
    QCOMPARE(pathOf(timeline), QStringLiteral("/:/timeline"));
    QCOMPARE(queryValue(timeline, QStringLiteral("ratingKey")), QStringLiteral("101"));
    QCOMPARE(queryValue(timeline, QStringLiteral("key")), QStringLiteral("/library/metadata/101"));
    QCOMPARE(queryValue(timeline, QStringLiteral("state")), QStringLiteral("playing"));
    QCOMPARE(queryValue(timeline, QStringLiteral("time")), QStringLiteral("60000"));
    QCOMPARE(queryValue(timeline, QStringLiteral("duration")), QStringLiteral("5400000"));
    QCOMPARE(queryValue(timeline, QStringLiteral("X-Plex-Token")), QStringLiteral("tok"));

    // 负数位置按 0 处理
    server.requests.clear();
    state.positionSeconds = -5.0;
    QVERIFY(adapter.reportProgress(QStringLiteral("s1"), item, state).ok);
    QCOMPARE(queryValue(server.requests.at(0), QStringLiteral("time")), QStringLiteral("0"));

    // 已看完：走 scrobble
    server.requests.clear();
    state.played = true;
    QVERIFY(adapter.reportProgress(QStringLiteral("s1"), item, state).ok);
    QCOMPARE(server.requests.size(), 1);
    QCOMPARE(pathOf(server.requests.at(0)), QStringLiteral("/:/scrobble"));
    QCOMPARE(queryValue(server.requests.at(0), QStringLiteral("key")), QStringLiteral("101"));
    QCOMPARE(queryValue(server.requests.at(0),
                        QStringLiteral("identifier")),
             QStringLiteral("com.plexapp.plugins.library"));

    server.setHandler([](const MockServer::Record &) { return failure(500); });
    const auto scrobbleFailed = adapter.reportProgress(QStringLiteral("s1"), item, state);
    QVERIFY(!scrobbleFailed.ok);
    QVERIFY(!scrobbleFailed.error.isEmpty());

    state.played = false;
    const auto timelineFailed = adapter.reportProgress(QStringLiteral("s1"), item, state);
    QVERIFY(!timelineFailed.ok);
    QVERIFY(!timelineFailed.error.isEmpty());

    adapter.restoreSession(deadUrl(), QStringLiteral("tok"));
    const auto unreachable = adapter.reportProgress(QStringLiteral("s1"), item, state);
    QVERIFY(!unreachable.ok);
    QVERIFY(!unreachable.error.isEmpty());
}

// ---------------------------------------------------------------- MediaLibraryService

void TestMediaServer::mediaServiceViewModeAndRoots()
{
    QTemporaryDir config;
    QTemporaryDir mediaA;
    QTemporaryDir mediaB;
    QVERIFY(config.isValid() && mediaA.isValid() && mediaB.isValid());
    ConfigDirOverride guard(config.path());

    QFile clip(mediaA.path() + "/a.mp4");
    QVERIFY(clip.open(QIODevice::WriteOnly));
    clip.write("x");
    clip.close();

    Settings settings(config.path() + "/settings.toml");
    settings.setValue(QStringLiteral("library.roots"),
                      QStringList{mediaA.path(), QStringLiteral("   "),
                                  mediaA.path() + "/missing", mediaB.path()});
    settings.setValue(QStringLiteral("library.viewMode"), QStringLiteral("list"));
    QVERIFY(settings.save());

    MediaLibraryService service;
    service.setSettings(&settings);
    QSignalSpy viewSpy(&service, &MediaLibraryService::viewModeChanged);
    QSignalSpy rootsSpy(&service, &MediaLibraryService::rootsChanged);
    service.load();

    QCOMPARE(service.viewMode(), QStringLiteral("list"));
    QCOMPARE(service.roots().size(), 2); // 空白与不存在的目录被剔除
    QVERIFY(viewSpy.count() >= 1);
    QVERIFY(rootsSpy.count() >= 1);
    QVERIFY(service.available());
    QTRY_VERIFY_WITH_TIMEOUT(!service.scanning(), 60000);

    // 非法视图模式忽略；重复设置同一模式不重复发信号
    service.setViewMode(QStringLiteral("grid"));
    QCOMPARE(service.viewMode(), QStringLiteral("list"));
    viewSpy.clear();
    service.setViewMode(QStringLiteral("list"));
    QCOMPARE(viewSpy.count(), 0);
    service.setViewMode(QStringLiteral("poster"));
    QCOMPARE(service.viewMode(), QStringLiteral("poster"));
    QCOMPARE(viewSpy.count(), 1);
    QCOMPARE(settings.value(QStringLiteral("library.viewMode")).toString(),
             QStringLiteral("poster"));

    // 删除根目录：不存在的路径为 no-op，存在的路径从配置里移除并落盘
    service.removeRoot(mediaA.path() + "/missing");
    QCOMPARE(service.roots().size(), 2);
    service.removeRoot(QDir::fromNativeSeparators(mediaA.path()));
    QCOMPARE(service.roots().size(), 1);
    QCOMPARE(settings.value(QStringLiteral("library.roots")).toStringList().size(), 1);
    service.removeRoot(QDir::fromNativeSeparators(mediaB.path()));
    QCOMPARE(service.roots().size(), 0);
    QCOMPARE(settings.value(QStringLiteral("library.roots")).toStringList().size(), 0);
    QTRY_VERIFY_WITH_TIMEOUT(!service.scanning(), 60000);
    QVERIFY(!service.available());

    // 未连接服务器且没有本地根目录：refresh 立即通知界面，进度回写直接失败
    QSignalSpy librarySpy(&service, &MediaLibraryService::libraryChanged);
    service.refresh();
    QCOMPARE(librarySpy.count(), 1);
    QVERIFY(!service.reportRemoteProgress(QStringLiteral("http://example/x"), 10.0));
    QVERIFY(!service.serverConnected());
    QVERIFY(!service.serverFailed());
    QVERIFY(service.serverStatus().isEmpty());
}

void TestMediaServer::mediaServiceIndexAndThumbCache()
{
    QTemporaryDir config;
    QTemporaryDir media;
    QVERIFY(config.isValid() && media.isValid());
    ConfigDirOverride guard(config.path());

    const QString clip = QDir::fromNativeSeparators(media.path() + "/clip.mp4");
    QFile clipFile(clip);
    QVERIFY(clipFile.open(QIODevice::WriteOnly));
    clipFile.write("x");
    clipFile.close();

    const QString thumbs = config.path() + "/library/thumbs";
    QVERIFY(QDir().mkpath(thumbs));
    QFile poster(thumbs + "/poster.jpg");
    QVERIFY(poster.open(QIODevice::WriteOnly));
    poster.write("jpeg");
    poster.close();

    // 索引里：1 条有效（海报存在）、1 条源文件缺失、1 条缺 path、1 条海报缺失。
    const QJsonArray entries{
        QJsonObject{{QStringLiteral("id"), QStringLiteral("1")},
                    {QStringLiteral("title"), QStringLiteral("clip")},
                    {QStringLiteral("path"), clip},
                    {QStringLiteral("poster"), QDir::fromNativeSeparators(thumbs + "/poster.jpg")}},
        QJsonObject{{QStringLiteral("path"), QDir::fromNativeSeparators(media.path() + "/gone.mp4")}},
        QJsonObject{{QStringLiteral("title"), QStringLiteral("no-path")}},
        QJsonObject{{QStringLiteral("path"), clip},
                    {QStringLiteral("poster"), QDir::fromNativeSeparators(config.path() + "/nope.jpg")}},
    };
    QVERIFY(QDir().mkpath(config.path() + "/library"));
    QFile index(config.path() + "/library/index.json");
    QVERIFY(index.open(QIODevice::WriteOnly));
    index.write(QJsonDocument(QJsonObject{{QStringLiteral("version"), 1},
                                          {QStringLiteral("items"), entries}})
                    .toJson());
    index.close();

    Settings settings(config.path() + "/settings.toml");
    QVERIFY(settings.save()); // 没有 roots，load() 不触发扫描

    MediaLibraryService service;
    service.setSettings(&settings);
    service.load();
    QCOMPARE(service.itemCount(), 2);
    QVERIFY(!service.scanning());
    const QVariantMap first = service.items().at(0).toMap();
    QVERIFY(first.value(QStringLiteral("poster")).toString().startsWith(QStringLiteral("file:")));
    const QVariantMap second = service.items().at(1).toMap();
    QVERIFY(second.value(QStringLiteral("poster")).toString().isEmpty());

    // 清空缩略图缓存：目录清空 + 本地条目海报置空
    service.clearThumbCache();
    QVERIFY(QDir(thumbs).entryList(QDir::Files).isEmpty());
    for (const QVariant &entry : service.items())
        QVERIFY(entry.toMap().value(QStringLiteral("poster")).toString().isEmpty());
    QVERIFY(service.scanStatus().contains(QStringLiteral("已清理缩略图缓存")));

    // 重建索引：索引文件删除、本地条目清空
    service.rebuildLibraryIndex();
    QCOMPARE(service.itemCount(), 0);
    QVERIFY(!QFile::exists(service.indexFile()));
    QVERIFY(service.scanStatus().contains(QStringLiteral("索引已删除")));

    // 非法索引（数组而非对象）按空库处理，不崩溃
    QFile broken(config.path() + "/library/index.json");
    QVERIFY(broken.open(QIODevice::WriteOnly));
    broken.write("[1,2,3]");
    broken.close();
    MediaLibraryService reloaded;
    reloaded.setSettings(&settings);
    reloaded.load();
    QCOMPARE(reloaded.itemCount(), 0);
}

void TestMediaServer::mediaServiceTrimThumbCache()
{
    QTemporaryDir config;
    QVERIFY(config.isValid());
    ConfigDirOverride guard(config.path());

    const QString thumbs = config.path() + "/library/thumbs";

    // 无 settings：默认 2000 MB，目录不存在时为 no-op
    MediaLibraryService bare;
    bare.trimThumbCache();
    QVERIFY(bare.scanStatus().contains(QStringLiteral("2000 MB")));

    QVERIFY(QDir().mkpath(thumbs));
    auto makeFile = [](const QString &path, qint64 bytes) {
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly))
            return false;
        file.write("x");
        const bool resized = file.resize(bytes);
        file.close();
        return resized;
    };
    QVERIFY(makeFile(thumbs + "/old.jpg", 1024));
    QVERIFY(makeFile(thumbs + "/mid.jpg", 1024));
    QVERIFY(makeFile(thumbs + "/big.jpg", 120LL * 1024 * 1024));

    Settings settings(config.path() + "/settings.toml");
    settings.setValue(QStringLiteral("storage.thumbCacheLimitMb"), 5000);
    QVERIFY(settings.save());
    MediaLibraryService service;
    service.setSettings(&settings);
    service.trimThumbCache();
    QVERIFY2(service.scanStatus().contains(QStringLiteral("未超过上限 5000 MB")),
             qPrintable(service.scanStatus()));
    QCOMPARE(QDir(thumbs).entryList(QDir::Files).size(), 3);

    // 低于下限的配置被夹到 100 MB：120 MB 超限，最旧优先全部淘汰
    settings.setValue(QStringLiteral("storage.thumbCacheLimitMb"), 5);
    QVERIFY(settings.save());
    service.trimThumbCache();
    QVERIFY2(service.scanStatus().contains(QStringLiteral("100 MB")),
             qPrintable(service.scanStatus()));
    QVERIFY(service.scanStatus().contains(QStringLiteral("清理")));
    QCOMPARE(QDir(thumbs).entryList(QDir::Files).size(), 0);
}

void TestMediaServer::mediaServiceTestServerConnection()
{
    MockServer server;
    QVERIFY(server.start());
    server.setHandler([](const MockServer::Record &record) {
        const QString path = pathOf(record);
        if (path == "/Users/AuthenticateByName") {
            const QJsonObject payload = parseJson(record.body);
            if (payload.value(QStringLiteral("Pw")).toString() == QLatin1String("bad"))
                return failure(401);
            return okJson(jellyfinLoginBody());
        }
        if (path == "/Users/Me")
            return okJson(QJsonObject{{QStringLiteral("Id"), QStringLiteral("user-9")}});
        if (path == "/System/Info")
            return okJson(QJsonObject{{QStringLiteral("Version"), QStringLiteral("10.9.0")}});
        if (path == "/identity")
            return MockServer::Response{200, plexIdentityXml(QStringLiteral("1.40.0")),
                                        "text/xml"};
        return failure(404);
    });

    MediaLibraryService service;
    QSignalSpy statusSpy(&service, &MediaLibraryService::serverStatusChanged);

    // 密码登录：只验证不落盘、不建会话
    QVERIFY(service.testServerConnection(QStringLiteral("jellyfin"), server.base().toString(),
                                         QStringLiteral("alice"), QStringLiteral("pw"),
                                         QStringLiteral("password")));
    QVERIFY2(service.serverStatus().contains(QStringLiteral("连接成功：Jellyfin 10.9.0")),
             qPrintable(service.serverStatus()));
    QVERIFY(!service.serverFailed());
    QVERIFY(!service.serverConnected());
    QCOMPARE(statusSpy.count(), 1);

    // API Key 登录
    QVERIFY(service.testServerConnection(QStringLiteral("emby"), server.base().toString(),
                                         QString(), QStringLiteral("key-1"),
                                         QStringLiteral("apikey")));
    QVERIFY2(service.serverStatus().contains(QStringLiteral("连接成功：Emby")),
             qPrintable(service.serverStatus()));

    // Plex：X-Plex-Token 登录（/identity 探测），已接入服务器选择
    QVERIFY(service.testServerConnection(QStringLiteral("plex"), server.base().toString(),
                                         QString(), QStringLiteral("plex-token"),
                                         QStringLiteral("apikey")));
    QVERIFY2(service.serverStatus().contains(QStringLiteral("连接成功：Plex 1.40.0")),
             qPrintable(service.serverStatus()));
    QVERIFY(!service.serverFailed());

    // 不支持的类型
    QVERIFY(!service.testServerConnection(QStringLiteral("smb"), server.base().toString(),
                                          QStringLiteral("a"), QStringLiteral("b"),
                                          QStringLiteral("password")));
    QVERIFY(service.serverStatus().contains(QStringLiteral("不支持的服务器类型")));
    QVERIFY(service.serverFailed());

    // 认证被拒：状态明确写「认证失败」
    QVERIFY(!service.testServerConnection(QStringLiteral("jellyfin"), server.base().toString(),
                                          QStringLiteral("alice"), QStringLiteral("bad"),
                                          QStringLiteral("password")));
    QVERIFY2(service.serverStatus().startsWith(QStringLiteral("认证失败")),
             qPrintable(service.serverStatus()));
    QVERIFY(service.serverFailed());

    // API Key 为空：failureText 走「含 API Key → 认证失败」分支
    QVERIFY(!service.testServerConnection(QStringLiteral("jellyfin"), server.base().toString(),
                                          QString(), QString(), QStringLiteral("apikey")));
    QVERIFY2(service.serverStatus().startsWith(QStringLiteral("认证失败：")),
             qPrintable(service.serverStatus()));

    // 不可达：与认证失败区分开
    QVERIFY(!service.testServerConnection(QStringLiteral("jellyfin"), deadUrl().toString(),
                                          QStringLiteral("a"), QStringLiteral("b"),
                                          QStringLiteral("password")));
    QVERIFY2(service.serverStatus().startsWith(QStringLiteral("无法连接（不可达）")),
             qPrintable(service.serverStatus()));
    QVERIFY(service.serverFailed());

    // 保存入口对不支持的类型直接拒绝（不会写入系统凭据）
    QVERIFY(!service.saveServerConnection(QStringLiteral("smb"), server.base().toString(),
                                          QStringLiteral("a"), QStringLiteral("b"),
                                          QStringLiteral("password")));
    QVERIFY(!service.serverConnected());
}

void TestMediaServer::mediaServiceAdapterRegistry()
{
    MediaLibraryService service;
    QSignalSpy spy(&service, &MediaLibraryService::adaptersChanged);

    service.registerAdapter(nullptr);
    QCOMPARE(service.adapterCount(), 0);
    QCOMPARE(spy.count(), 0);

    service.registerAdapter(std::make_shared<JellyfinAdapter>(MediaServerAdapter::Kind::Jellyfin));
    QCOMPARE(service.adapterCount(), 1);
    QCOMPARE(spy.count(), 1);
    QCOMPARE(service.adapters().first()->id(), QStringLiteral("jellyfin"));

    service.registerAdapter(std::make_shared<PlexAdapter>());
    QCOMPARE(service.adapterCount(), 2);
    QCOMPARE(spy.count(), 2);

    service.unregisterAdapter(QStringLiteral("plex"));
    QCOMPARE(service.adapterCount(), 1);
    service.unregisterAdapter(QStringLiteral("plex"));
    QCOMPARE(service.adapterCount(), 1);
    QCOMPARE(spy.count(), 3);
}

// 两台已保存服务器同时连接：条目必须聚合到同一个媒体库视图里。
void TestMediaServer::mediaServiceAggregatesSavedServers()
{
#if defined(Q_OS_MACOS)
    QSKIP("macOS 钥匙串在无头 CI 下不可用，转人工验收");
#endif
    QVERIFY(credential::supported());

    // 独立凭据 target：不读写真实的 Palune/media-server。
    const QString serviceName =
        QStringLiteral("PaluneAggregateTest-%1").arg(QCoreApplication::applicationPid());
    // Linux CI 无 Secret Service（无桌面会话）时 libsecret 写入失败，聚合链路无法建立；
    // 与 credentialStoreRoundTrip 一致，探测失败即跳过，避免把环境问题当成功能回归。
    const QString probeAccount = QStringLiteral("credential-probe");
    if (!credential::write(serviceName, probeAccount, QStringLiteral("1"))) {
        QSKIP("本机系统凭据存储不可用，跳过多服务器聚合验证");
    }
    credential::remove(serviceName, probeAccount);
    qputenv("PALUNE_MEDIA_CREDENTIAL_SERVICE", serviceName.toUtf8());
    struct EnvRestore {
        ~EnvRestore() { qunsetenv("PALUNE_MEDIA_CREDENTIAL_SERVICE"); }
    } envRestore;
    CredentialCleanup cleanup(serviceName, QStringLiteral("media-server"));

    QTemporaryDir config;
    QVERIFY(config.isValid());
    ConfigDirOverride guard(config.path());

    auto makeHandler = [](const QString &itemId, const QString &name) {
        return [itemId, name](const MockServer::Record &record) {
            if (record.path == QStringLiteral("/Users/AuthenticateByName"))
                return okJson(jellyfinLoginBody());
            if (record.path == QStringLiteral("/Users/Me"))
                return okJson(QJsonObject{{QStringLiteral("Id"), QStringLiteral("user-1")}});
            if (record.path == QStringLiteral("/System/Info"))
                return okJson(QJsonObject{{QStringLiteral("Version"), QStringLiteral("10.9.0")}});
            if (record.path == QStringLiteral("/Users/user-1/Views")) {
                const QJsonObject library{{QStringLiteral("Id"), QStringLiteral("lib-1")},
                                          {QStringLiteral("Name"), QStringLiteral("Movies")}};
                return okJson(QJsonObject{
                    {QStringLiteral("Items"), QJsonArray{library}}});
            }
            if (record.path.startsWith("/Users/user-1/Items")) {
                const QJsonArray streams{
                    QJsonObject{{QStringLiteral("Type"), QStringLiteral("Video")},
                                {QStringLiteral("Codec"), QStringLiteral("h264")}},
                    QJsonObject{{QStringLiteral("Type"), QStringLiteral("Audio")},
                                {QStringLiteral("Codec"), QStringLiteral("aac")}}};
                const QJsonArray sources{
                    QJsonObject{{QStringLiteral("Id"), QStringLiteral("src-") + itemId},
                                {QStringLiteral("Container"), QStringLiteral("mkv")},
                                {QStringLiteral("MediaStreams"), streams}}};
                const QJsonObject item{{QStringLiteral("Id"), itemId},
                                       {QStringLiteral("Name"), name},
                                       {QStringLiteral("Type"), QStringLiteral("Movie")},
                                       {QStringLiteral("RunTimeTicks"), 600000000.0},
                                       // T-37 检索元数据：一路要透到 items()。
                                       {QStringLiteral("Genres"),
                                        QJsonArray{QStringLiteral("动画")}},
                                       {QStringLiteral("ProductionYear"), 2024},
                                       {QStringLiteral("People"),
                                        QJsonArray{QJsonObject{
                                            {QStringLiteral("Name"), QStringLiteral("演员甲")},
                                            {QStringLiteral("Type"), QStringLiteral("Actor")}}}},
                                       {QStringLiteral("UserData"),
                                        QJsonObject{{QStringLiteral("LastPlayedDate"),
                                                     QStringLiteral(
                                                         "2026-12-26T08:00:00.0000000Z")}}},
                                       {QStringLiteral("MediaSources"), sources}};
                return okJson(QJsonObject{{QStringLiteral("Items"), QJsonArray{item}}});
            }
            return failure(404);
        };
    };

    MockServer first;
    MockServer second;
    QVERIFY(first.start());
    QVERIFY(second.start());
    first.setHandler(makeHandler(QStringLiteral("movie-a"), QStringLiteral("Alpha")));
    second.setHandler(makeHandler(QStringLiteral("movie-b"), QStringLiteral("Beta")));

    Settings settings(config.path() + QStringLiteral("/settings.toml"));
    MediaLibraryService service;
    service.setSettings(&settings);
    service.load();

    // 两次保存 = 两台服务器；第二次保存不应把第一台踢掉。
    QVERIFY2(service.saveServerConnection(QStringLiteral("jellyfin"), first.base().toString(),
                                          QStringLiteral("alice"), QStringLiteral("pw"),
                                          QStringLiteral("password")),
             qPrintable(service.serverStatus()));
    QVERIFY2(service.saveServerConnection(QStringLiteral("jellyfin"), second.base().toString(),
                                          QStringLiteral("alice"), QStringLiteral("pw"),
                                          QStringLiteral("password")),
             qPrintable(service.serverStatus()));
    QCOMPARE(service.serverProfiles().size(), 2);

    QElapsedTimer wait;
    wait.start();
    while (wait.elapsed() < 8000 && service.items().size() != 2)
        QTest::qWait(50);
    QVERIFY2(service.items().size() == 2, qPrintable(service.serverStatus()));
    QStringList titles;
    for (const QVariant &entry : service.items())
        titles << entry.toMap().value(QStringLiteral("title")).toString();
    QVERIFY2(titles.contains(QStringLiteral("Alpha")), qPrintable(titles.join(',')));
    QVERIFY2(titles.contains(QStringLiteral("Beta")), qPrintable(titles.join(',')));
    QVERIFY2(service.serverStatus().contains(QStringLiteral("已连接 2 台服务器 · 2 项")),
             qPrintable(service.serverStatus()));

    // 条目 id 必须带服务器前缀：两台服务器的协议 id 可能重名。
    QStringList serverIds;
    for (const QVariant &entry : service.items()) {
        const QVariantMap map = entry.toMap();
        const QString serverId = map.value(QStringLiteral("serverId")).toString();
        QVERIFY(!serverId.isEmpty());
        QVERIFY2(map.value(QStringLiteral("id")).toString().startsWith(serverId + QLatin1Char(':')),
                 qPrintable(map.value(QStringLiteral("id")).toString()));
        serverIds << serverId;
    }
    QCOMPARE(serverIds.size(), 2);
    QVERIFY(serverIds.at(0) != serverIds.at(1));

    // T-37：检索元数据要从适配器一路透到 QML 用的 items()，否则界面无从筛选。
    for (const QVariant &entry : service.items()) {
        const QVariantMap map = entry.toMap();
        const QVariantList genres = map.value(QStringLiteral("genres")).toList();
        QCOMPARE(genres.size(), 1);
        QCOMPARE(genres.at(0).toString(), QStringLiteral("动画"));
        QCOMPARE(map.value(QStringLiteral("year")).toInt(), 2024);
        const QVariantList actors = map.value(QStringLiteral("actors")).toList();
        QCOMPARE(actors.size(), 1);
        QCOMPARE(actors.at(0).toString(), QStringLiteral("演员甲"));
        QVERIFY(map.value(QStringLiteral("lastPlayedMs")).toLongLong() > 0);
    }

    // 配置列表带类型与真实在线状态（刷新成功后两台的 failure 都为空）。
    const QVariantList profiles = service.serverProfiles();
    QCOMPARE(profiles.size(), 2);
    for (const QVariant &entry : profiles) {
        const QVariantMap profile = entry.toMap();
        QCOMPARE(profile.value(QStringLiteral("kind")).toString(), QStringLiteral("jellyfin"));
        QVERIFY(profile.value(QStringLiteral("online")).toBool());
        QVERIFY(profile.value(QStringLiteral("failure")).toString().isEmpty());
        QVERIFY(!profile.value(QStringLiteral("name")).toString().isEmpty());
    }

    // 别名落盘并立即反映到配置名与媒体库条目的来源名。
    const QString aliasTarget = serverIds.at(0);
    QVERIFY(service.setServerAlias(aliasTarget, QStringLiteral("客厅")));
    for (const QVariant &entry : service.serverProfiles()) {
        const QVariantMap profile = entry.toMap();
        if (profile.value(QStringLiteral("id")).toString() != aliasTarget)
            continue;
        QCOMPARE(profile.value(QStringLiteral("alias")).toString(), QStringLiteral("客厅"));
        QCOMPARE(profile.value(QStringLiteral("name")).toString(), QStringLiteral("客厅"));
    }
    for (const QVariant &entry : service.items()) {
        const QVariantMap map = entry.toMap();
        if (map.value(QStringLiteral("serverId")).toString() != aliasTarget)
            continue;
        QCOMPARE(map.value(QStringLiteral("serverName")).toString(), QStringLiteral("客厅"));
    }

    // B4：每台都要能回答「什么时候确认过」，逐台重试只动被点的那一台。
    // 之前「重试连接」是 refreshServerLibrary()，点一下会把所有服务器一起重拉。
    for (const QVariant &entry : service.serverProfiles())
        QVERIFY(entry.toMap().value(QStringLiteral("lastCheckedMs")).toLongLong() > 0);

    QString firstId;
    QString secondId;
    for (const QVariant &entry : service.serverProfiles()) {
        const QVariantMap profile = entry.toMap();
        const int port = QUrl(profile.value(QStringLiteral("url")).toString()).port();
        if (port == first.serverPort())
            firstId = profile.value(QStringLiteral("id")).toString();
        else if (port == second.serverPort())
            secondId = profile.value(QStringLiteral("id")).toString();
    }
    QVERIFY(!firstId.isEmpty());
    QVERIFY(!secondId.isEmpty());

    qint64 secondChecked = 0;
    int secondItems = 0;
    for (const QVariant &entry : service.serverProfiles()) {
        const QVariantMap profile = entry.toMap();
        if (profile.value(QStringLiteral("id")).toString() != secondId)
            continue;
        secondChecked = profile.value(QStringLiteral("lastCheckedMs")).toLongLong();
        secondItems = profile.value(QStringLiteral("itemCount")).toInt();
    }
    QVERIFY(secondChecked > 0);

    // 让第一台开始连不上：逐台重试后只有它变失败，第二台连「检查时间」都不该被刷新。
    first.setHandler([](const MockServer::Record &) { return failure(503); });
    QTest::qWait(2); // 保证时间戳有可见差别（毫秒精度）
    service.refreshServerProfile(firstId);

    const auto profileOf = [&service](const QString &id) {
        for (const QVariant &entry : service.serverProfiles()) {
            const QVariantMap profile = entry.toMap();
            if (profile.value(QStringLiteral("id")).toString() == id)
                return profile;
        }
        return QVariantMap{};
    };
    QTRY_VERIFY_WITH_TIMEOUT(!profileOf(firstId).value(QStringLiteral("failure"))
                                  .toString().isEmpty(), 8000);
    QVERIFY(!profileOf(firstId).value(QStringLiteral("online")).toBool());
    const QVariantMap untouched = profileOf(secondId);
    QVERIFY(untouched.value(QStringLiteral("online")).toBool());
    QCOMPARE(untouched.value(QStringLiteral("itemCount")).toInt(), secondItems);
    QCOMPARE(untouched.value(QStringLiteral("lastCheckedMs")).toLongLong(), secondChecked);

    // 恢复后同一入口能让这一台自己回来，另一台仍不被牵连。
    first.setHandler(makeHandler(QStringLiteral("movie-a"), QStringLiteral("Alpha")));
    QTest::qWait(2);
    service.refreshServerProfile(firstId);
    QTRY_VERIFY_WITH_TIMEOUT(profileOf(firstId).value(QStringLiteral("failure"))
                                 .toString().isEmpty(), 8000);
    QVERIFY(profileOf(firstId).value(QStringLiteral("online")).toBool());
    QVERIFY(profileOf(firstId).value(QStringLiteral("lastCheckedMs")).toLongLong() > 0);
    QCOMPARE(profileOf(secondId).value(QStringLiteral("lastCheckedMs")).toLongLong(), secondChecked);

    // 删除其中一台：另一台条目仍在，回到单台聚合状态。
    const QString active = [&service]() {
        for (const QVariant &entry : service.serverProfiles()) {
            if (entry.toMap().value(QStringLiteral("active")).toBool())
                return entry.toMap().value(QStringLiteral("id")).toString();
        }
        return QString();
    }();
    QVERIFY(!active.isEmpty());
    service.removeServerProfile(active);
    QCOMPARE(service.serverProfiles().size(), 1);
    QTRY_VERIFY_WITH_TIMEOUT(service.items().size() == 1, 5000);
}

// 占位 URL 只能用「同主机同端口」那台服务器的令牌还原；
// 未知主机必须返回空，不能借用其它服务器的令牌。
void TestMediaServer::mediaServiceResolvesOnlyMatchingServerToken()
{
#if defined(Q_OS_MACOS)
    QSKIP("macOS 钥匙串在无头 CI 下不可用，转人工验收");
#endif
    QVERIFY(credential::supported());

    const QString serviceName =
        QStringLiteral("PaluneTokenScopeTest-%1").arg(QCoreApplication::applicationPid());
    const QString probeAccount = QStringLiteral("credential-probe");
    if (!credential::write(serviceName, probeAccount, QStringLiteral("1"))) {
        QSKIP("本机系统凭据存储不可用，跳过多服务器令牌作用域验证");
    }
    credential::remove(serviceName, probeAccount);
    qputenv("PALUNE_MEDIA_CREDENTIAL_SERVICE", serviceName.toUtf8());
    struct EnvRestore {
        ~EnvRestore() { qunsetenv("PALUNE_MEDIA_CREDENTIAL_SERVICE"); }
    } envRestore;
    CredentialCleanup cleanup(serviceName, QStringLiteral("media-server"));

    QTemporaryDir config;
    QVERIFY(config.isValid());
    ConfigDirOverride guard(config.path());

    MockServer server;
    QVERIFY(server.start());
    server.setHandler([](const MockServer::Record &record) {
        if (record.path == QStringLiteral("/Users/AuthenticateByName"))
            return okJson(jellyfinLoginBody());
        if (record.path == QStringLiteral("/Users/Me"))
            return okJson(QJsonObject{{QStringLiteral("Id"), QStringLiteral("user-1")}});
        if (record.path == QStringLiteral("/System/Info"))
            return okJson(QJsonObject{{QStringLiteral("Version"), QStringLiteral("10.9.0")}});
        if (record.path == QStringLiteral("/Users/user-1/Views"))
            return okJson(QJsonObject{{QStringLiteral("Items"), QJsonArray{}}});
        if (record.path.startsWith("/Users/user-1/Items"))
            return okJson(QJsonObject{{QStringLiteral("Items"), QJsonArray{}}});
        return failure(404);
    });

    Settings settings(config.path() + QStringLiteral("/settings.toml"));
    MediaLibraryService service;
    service.setSettings(&settings);
    service.load();
    QVERIFY2(service.saveServerConnection(QStringLiteral("jellyfin"), server.base().toString(),
                                          QStringLiteral("alice"), QStringLiteral("pw"),
                                          QStringLiteral("password")),
             qPrintable(service.serverStatus()));

    // 保存会触发后台拉库：必须让事件循环把 mock 请求处理完，
    // 否则进程退出时线程池会与 MockServer 互相等待。
    QElapsedTimer wait;
    wait.start();
    while (wait.elapsed() < 5000 && service.serverBusy())
        QTest::qWait(20);

    const QString matched =
        server.base().toString() + QStringLiteral("/stream?api_key=PALUNE_TOKEN");
    QVERIFY2(service.resolvePlaybackUrl(matched).contains(QStringLiteral("tok-123")),
             qPrintable(service.resolvePlaybackUrl(matched)));

    const QString unknownHost =
        QStringLiteral("http://unknown.invalid/stream?api_key=PALUNE_TOKEN");
    QVERIFY(service.resolvePlaybackUrl(unknownHost).isEmpty());
}

// 仅凭 settings 里的多服务器配置（没有凭据）：配置解析、别名、主服务器切换、
// 库筛选/播放模式落盘，以及删除配置后的主服务器回退与旧版键清理。
void TestMediaServer::mediaServiceProfilesAliasAndRemoval()
{
    const QString serviceName =
        QStringLiteral("PaluneProfilesTest-%1").arg(QCoreApplication::applicationPid());
    CredentialServiceOverride credentials(serviceName);
    CredentialCleanup cleanup(serviceName, QStringLiteral("media-server"));

    QTemporaryDir config;
    QVERIFY(config.isValid());
    ConfigDirOverride guard(config.path());

    Settings settings(config.path() + QStringLiteral("/settings.toml"));
    const QJsonArray profiles{
        QJsonObject{{QStringLiteral("id"), QStringLiteral("prof-a")},
                    {QStringLiteral("kind"), QStringLiteral("jellyfin")},
                    {QStringLiteral("url"), QStringLiteral("http://127.0.0.1:18096")},
                    {QStringLiteral("user"), QStringLiteral("alice")},
                    {QStringLiteral("userId"), QStringLiteral("user-1")},
                    {QStringLiteral("account"), QStringLiteral("alice")},
                    {QStringLiteral("authMode"), QStringLiteral("password")}},
        QJsonObject{{QStringLiteral("id"), QStringLiteral("prof-b")},
                    {QStringLiteral("kind"), QStringLiteral("emby")},
                    {QStringLiteral("url"), QStringLiteral("http://127.0.0.1:18097")},
                    {QStringLiteral("user"), QStringLiteral("bob")},
                    {QStringLiteral("account"), QStringLiteral("bob")},
                    {QStringLiteral("authMode"), QStringLiteral("password")}},
        QJsonObject{{QStringLiteral("id"), QStringLiteral("prof-c")},
                    {QStringLiteral("kind"), QStringLiteral("plex")},
                    {QStringLiteral("url"), QStringLiteral("http://plex.example:32400")}},
    };
    settings.setValue(QStringLiteral("media.servers"), profilesToJson(profiles));
    settings.setValue(QStringLiteral("media.server.id"), QStringLiteral("prof-a"));
    settings.setValue(QStringLiteral("media.server.libraryId"), QStringLiteral("lib-1"));
    QVERIFY(settings.save());

    MediaLibraryService service;
    service.setSettings(&settings);
    service.load();
    QTest::qWait(900); // 让 load() 延迟的刷新先跑完：无凭据时统一落到失败态

    QCOMPARE(service.serverProfiles().size(), 3);
    // serverConnected 只表示「有配置/会话」，不代表凭据可用。
    QVERIFY(service.serverConnected());
    QVERIFY(service.serverFailed());
    QVERIFY(service.serverStatus().contains(QStringLiteral("缺少凭据")));
    QCOMPARE(service.serverKind(), QStringLiteral("jellyfin"));
    QCOMPARE(service.serverUrl(), QStringLiteral("http://127.0.0.1:18096"));
    QCOMPARE(service.serverAccount(), QStringLiteral("alice"));

    QVariantMap first = service.serverProfiles().at(0).toMap();
    QCOMPARE(first.value(QStringLiteral("name")).toString(), QStringLiteral("127.0.0.1:18096"));
    QVERIFY(first.value(QStringLiteral("active")).toBool());
    QVERIFY(!first.value(QStringLiteral("connected")).toBool());
    QVERIFY(!first.value(QStringLiteral("online")).toBool());
    QVERIFY(first.value(QStringLiteral("failure")).toString().contains(QStringLiteral("缺少凭据")));

    // 别名落盘并立即反映到配置名。
    QVERIFY(service.setServerAlias(QStringLiteral("prof-a"), QStringLiteral("  客厅  ")));
    first = service.serverProfiles().at(0).toMap();
    QCOMPARE(first.value(QStringLiteral("alias")).toString(), QStringLiteral("客厅"));
    QCOMPARE(first.value(QStringLiteral("name")).toString(), QStringLiteral("客厅"));
    QVERIFY(settings.value(QStringLiteral("media.servers"))
                .toString()
                .contains(QStringLiteral("客厅")));
    QVERIFY(!service.setServerAlias(QString(), QStringLiteral("x")));
    QVERIFY(!service.setServerAlias(QStringLiteral("missing"), QStringLiteral("x")));
    QVERIFY(service.setServerAlias(QStringLiteral("prof-a"), QString())); // 清空后回退 host:port

    // 主服务器切换：没有凭据时只切换展示，不伪造连接。
    QVERIFY(service.selectServerProfile(QStringLiteral("prof-b")));
    QCOMPARE(service.serverKind(), QStringLiteral("emby"));
    QVERIFY(service.serverFailed());
    QVERIFY(service.serverStatus().contains(QStringLiteral("媒体服务器不可用")));
    QVERIFY(!service.selectServerProfile(QString()));
    QCOMPARE(service.serverStatus(), QStringLiteral("服务器配置不存在"));
    QVERIFY(!service.selectServerProfile(QStringLiteral("nope")));

    // 库筛选与播放模式落盘。
    service.selectServerLibrary(QStringLiteral("lib-2"));
    QCOMPARE(service.serverLibraryId(), QStringLiteral("lib-2"));
    QCOMPARE(settings.value(QStringLiteral("media.server.libraryId")).toString(),
             QStringLiteral("lib-2"));
    service.selectServerLibrary(QString());
    QVERIFY(settings.value(QStringLiteral("media.server.libraryId")).toString().isEmpty());

    service.setServerPlaybackMode(QStringLiteral("transcode"));
    QCOMPARE(service.serverPlaybackMode(), QStringLiteral("transcode"));
    QCOMPARE(settings.value(QStringLiteral("media.server.playbackMode")).toString(),
             QStringLiteral("transcode"));
    service.setServerPlaybackMode(QStringLiteral("transcode")); // 同值早退
    service.setServerPlaybackMode(QStringLiteral("bogus"));
    QCOMPARE(service.serverPlaybackMode(), QStringLiteral("auto"));
    service.setServerPlaybackMode(QStringLiteral("direct"));
    QCOMPARE(service.serverPlaybackMode(), QStringLiteral("direct"));

    // 删除当前主服务器：自动切到下一台；删空后清掉旧版键。
    service.removeServerProfile(QStringLiteral("prof-b"));
    QCOMPARE(service.serverProfiles().size(), 2);
    QCOMPARE(service.serverProfileId(), QStringLiteral("prof-a"));
    service.removeServerProfile(QStringLiteral("prof-a"));
    QCOMPARE(service.serverProfileId(), QStringLiteral("prof-c"));
    service.removeServerProfile(QStringLiteral("prof-c"));
    QCOMPARE(service.serverProfiles().size(), 0);
    QVERIFY(service.serverProfileId().isEmpty());
    QVERIFY(service.serverStatus().isEmpty());
    QVERIFY(settings.value(QStringLiteral("media.server.kind")).toString().isEmpty());
    QVERIFY(settings.value(QStringLiteral("media.server.url")).toString().isEmpty());
    service.removeServerConnection(); // 已无主配置：安全空操作
}

// 已保存配置 + 旧版明文 token：启动后补 token、拉库并聚合；
// 缺凭据的另一台只标失败，不影响在线服务器的条目。
void TestMediaServer::mediaServiceAggregatesFromSavedProfiles()
{
    const QString serviceName =
        QStringLiteral("PaluneSavedProfilesTest-%1").arg(QCoreApplication::applicationPid());
    CredentialServiceOverride credentials(serviceName);
    CredentialCleanup cleanup(serviceName, QStringLiteral("media-server"));

    MockServer server;
    QVERIFY(server.start());
    server.setHandler([](const MockServer::Record &record) {
        const QString path = pathOf(record);
        if (path == QStringLiteral("/Users/AuthenticateByName"))
            return okJson(jellyfinLoginBody());
        if (path == QStringLiteral("/Users/Me"))
            return okJson(QJsonObject{{QStringLiteral("Id"), QStringLiteral("user-1")}});
        if (path == QStringLiteral("/System/Info"))
            return okJson(QJsonObject{{QStringLiteral("Version"), QStringLiteral("10.9.0")}});
        if (path == QStringLiteral("/Users/user-1/Views"))
            return okJson(QJsonObject{
                {QStringLiteral("Items"),
                 QJsonArray{QJsonObject{{QStringLiteral("Id"), QStringLiteral("lib-1")},
                                        {QStringLiteral("Name"), QStringLiteral("Movies")}}}}});
        if (path.startsWith(QStringLiteral("/Users/user-1/Items")))
            return okJson(QJsonObject{
                {QStringLiteral("Items"), QJsonArray{jellyfinMovieItem(), jellyfinEpisodeItem()}},
                {QStringLiteral("TotalRecordCount"), 2}});
        return failure(404);
    });

    QTemporaryDir config;
    QVERIFY(config.isValid());
    ConfigDirOverride guard(config.path());

    Settings settings(config.path() + QStringLiteral("/settings.toml"));
    const QJsonArray profiles{
        QJsonObject{{QStringLiteral("id"), QStringLiteral("prof-a")},
                    {QStringLiteral("kind"), QStringLiteral("jellyfin")},
                    {QStringLiteral("url"), server.base().toString()},
                    {QStringLiteral("user"), QStringLiteral("alice")},
                    {QStringLiteral("userId"), QStringLiteral("user-1")},
                    {QStringLiteral("account"), QStringLiteral("alice")},
                    {QStringLiteral("authMode"), QStringLiteral("password")}},
        QJsonObject{{QStringLiteral("id"), QStringLiteral("prof-b")},
                    {QStringLiteral("kind"), QStringLiteral("emby")},
                    {QStringLiteral("url"), QStringLiteral("http://127.0.0.1:18097")},
                    {QStringLiteral("user"), QStringLiteral("bob")},
                    {QStringLiteral("account"), QStringLiteral("bob")}},
    };
    settings.setValue(QStringLiteral("media.servers"), profilesToJson(profiles));
    settings.setValue(QStringLiteral("media.server.id"), QStringLiteral("prof-a"));
    settings.setValue(QStringLiteral("media.server.token"), QStringLiteral("tok-123"));
    QVERIFY(settings.save());

    MediaLibraryService service;
    service.setSettings(&settings);
    service.load();
    QVERIFY(service.serverConnected());
    QTRY_VERIFY_WITH_TIMEOUT(service.itemCount() == 2, 15000);
    QCOMPARE(service.serverItems().size(), 2);
    QCOMPARE(service.serverLibraries().size(), 1);
    QCOMPARE(service.serverLibraries().at(0).toMap().value(QStringLiteral("id")).toString(),
             QStringLiteral("lib-1"));

    const QVariantList items = service.items();
    QCOMPARE(items.at(0).toMap().value(QStringLiteral("id")).toString(),
             QStringLiteral("prof-a:movie-1"));
    QCOMPARE(items.at(0).toMap().value(QStringLiteral("title")).toString(),
             QStringLiteral("迷宫"));
    QCOMPARE(items.at(1).toMap().value(QStringLiteral("title")).toString(),
             QStringLiteral("长剧 S02E03 — 第一集"));
    const QString stream = items.at(0).toMap().value(QStringLiteral("path")).toString();
    QVERIFY(stream.contains(QStringLiteral("api_key=tok-123")));
    const QString persisted = service.canonicalPersistUrl(stream);
    QVERIFY(persisted.contains(QStringLiteral("api_key=PALUNE_TOKEN")));
    QVERIFY(service.resolvePlaybackUrl(persisted).contains(QStringLiteral("api_key=tok-123")));

    const QVariantList profilesNow = service.serverProfiles();
    QCOMPARE(profilesNow.size(), 2);
    QVERIFY(profilesNow.at(0).toMap().value(QStringLiteral("online")).toBool());
    QCOMPARE(profilesNow.at(0).toMap().value(QStringLiteral("itemCount")).toInt(), 2);
    QVERIFY(!profilesNow.at(1).toMap().value(QStringLiteral("online")).toBool());
    QVERIFY(profilesNow.at(1).toMap().value(QStringLiteral("failure")).toString()
                .contains(QStringLiteral("缺少凭据")));
    QVERIFY2(service.serverStatus().contains(QStringLiteral("已连接 1/2 台服务器 · 2 项")),
             qPrintable(service.serverStatus()));

    // 别名立即反映到服务器条目；播放模式落盘并触发重新拉库。
    QVERIFY(service.setServerAlias(QStringLiteral("prof-a"), QStringLiteral("客厅")));
    QCOMPARE(service.items().at(0).toMap().value(QStringLiteral("serverName")).toString(),
             QStringLiteral("客厅"));
    service.setServerPlaybackMode(QStringLiteral("direct"));
    QCOMPARE(settings.value(QStringLiteral("media.server.playbackMode")).toString(),
             QStringLiteral("direct"));
    QTRY_VERIFY_WITH_TIMEOUT(!service.serverBusy(), 10000);
    QTRY_VERIFY_WITH_TIMEOUT(service.itemCount() == 2, 10000);

    service.removeServerProfile(QStringLiteral("prof-b"));
    QCOMPARE(service.serverProfiles().size(), 1);
    QVERIFY2(service.serverStatus().contains(QStringLiteral("已连接 1 台服务器 · 2 项")),
             qPrintable(service.serverStatus()));
}

// Plex 作为主服务器：分区列表、条目映射、续播位置与进度回写都走服务层。
void TestMediaServer::mediaServicePlexResumeAndProgress()
{
    const QString serviceName =
        QStringLiteral("PalunePlexServiceTest-%1").arg(QCoreApplication::applicationPid());
    CredentialServiceOverride credentials(serviceName);
    CredentialCleanup cleanup(serviceName, QStringLiteral("media-server"));

    MockServer server;
    QVERIFY(server.start());
    server.setHandler([](const MockServer::Record &record) {
        const QString path = pathOf(record);
        if (path == QStringLiteral("/library/sections"))
            return okXml(plexSectionsXml());
        if (path == QStringLiteral("/library/sections/1/all"))
            return okXml(plexMoviesXml());
        if (path == QStringLiteral("/:/timeline") || path == QStringLiteral("/:/scrobble"))
            return okJson(QJsonObject{});
        return failure(404);
    });

    QTemporaryDir config;
    QVERIFY(config.isValid());
    ConfigDirOverride guard(config.path());

    Settings settings(config.path() + QStringLiteral("/settings.toml"));
    const QJsonArray profiles{
        QJsonObject{{QStringLiteral("id"), QStringLiteral("plex-a")},
                    {QStringLiteral("kind"), QStringLiteral("plex")},
                    {QStringLiteral("url"), server.base().toString()},
                    {QStringLiteral("authMode"), QStringLiteral("apikey")}},
        QJsonObject{{QStringLiteral("id"), QStringLiteral("jf-b")},
                    {QStringLiteral("kind"), QStringLiteral("jellyfin")},
                    {QStringLiteral("url"), QStringLiteral("http://127.0.0.1:18097")}},
    };
    settings.setValue(QStringLiteral("media.servers"), profilesToJson(profiles));
    settings.setValue(QStringLiteral("media.server.id"), QStringLiteral("plex-a"));
    settings.setValue(QStringLiteral("media.server.token"), QStringLiteral("tok"));
    QVERIFY(settings.save());

    MediaLibraryService service;
    service.setSettings(&settings);
    service.load();
    QVERIFY(service.serverConnected());
    QTRY_VERIFY_WITH_TIMEOUT(service.itemCount() == 2, 15000);
    QCOMPARE(service.serverLibraries().size(), 2); // 音乐分区被过滤

    const QVariantList items = service.items();
    const QVariantMap movie = items.at(0).toMap();
    QCOMPARE(movie.value(QStringLiteral("id")).toString(), QStringLiteral("plex-a:101"));
    QCOMPARE(movie.value(QStringLiteral("title")).toString(), QStringLiteral("alien"));
    QCOMPARE(movie.value(QStringLiteral("folder")).toString(),
             QStringLiteral("127.0.0.1:%1").arg(server.base().port()));
    QCOMPARE(movie.value(QStringLiteral("resumeSeconds")).toDouble(), 600.0);
    QVERIFY(movie.value(QStringLiteral("played")).toBool());
    const QString stream = movie.value(QStringLiteral("path")).toString();
    QVERIFY(stream.contains(QStringLiteral("X-Plex-Token=tok")));
    QCOMPARE(service.remoteResumePosition(stream), 600.0);
    QCOMPARE(service.remoteResumePosition(QStringLiteral("http://unknown.invalid/x")), -1.0);
    QVERIFY2(service.serverStatus().contains(QStringLiteral("已连接 1/2 台服务器 · 2 项")),
             qPrintable(service.serverStatus()));

    // 播放中回写 timeline，停止时走 scrobble；未匹配/零位置直接拒绝。
    QVERIFY(service.reportRemoteProgress(stream, 120.5, false));
    QCOMPARE(queryValue(server.requests.last(), QStringLiteral("time")), QStringLiteral("120500"));
    QVERIFY(service.reportRemoteProgress(stream, 120.5, true));
    QCOMPARE(pathOf(server.requests.last()), QStringLiteral("/:/scrobble"));
    QVERIFY(!service.reportRemoteProgress(stream, 0.0, false));
    QVERIFY(!service.reportRemoteProgress(QStringLiteral("http://unknown.invalid/x"), 10.0,
                                          false));

    QVERIFY(service.setServerAlias(QStringLiteral("plex-a"), QStringLiteral("客厅")));
    QCOMPARE(service.items().at(0).toMap().value(QStringLiteral("serverName")).toString(),
             QStringLiteral("客厅"));

    service.removeServerProfile(QStringLiteral("jf-b"));
    QVERIFY2(service.serverStatus().contains(QStringLiteral("已连接 1 台服务器 · 2 项")),
             qPrintable(service.serverStatus()));
    service.removeServerProfile(QStringLiteral("plex-a"));
    QVERIFY(service.items().isEmpty());
}

// 持久化 URL 的 token 占位与还原，以及无会话时的进度/续播保护分支。
void TestMediaServer::mediaServiceUrlPlaceholdersAndGuards()
{
    MediaLibraryService service;

    QCOMPARE(service.remoteResumePosition(QString()), -1.0);
    QCOMPARE(service.remoteResumePosition(QStringLiteral("/tmp/a.mkv")), -1.0);
    QVERIFY(!service.reportRemoteProgress(QString(), 10.0, false));
    QVERIFY(!service.reportRemoteProgress(QStringLiteral("/tmp/a.mkv"), 10.0, false));
    QVERIFY(!service.reportRemoteProgress(QStringLiteral("/tmp/a.mkv"), 0.0, false));

    const QString api = QStringLiteral("http://h:8096/Videos/1/stream?api_key=abc&static=true");
    const QString persisted = service.canonicalPersistUrl(api);
    QUrlQuery persistedQuery{QUrl(persisted)};
    QCOMPARE(persistedQuery.queryItemValue(QStringLiteral("api_key")),
             QStringLiteral("PALUNE_TOKEN"));
    QCOMPARE(persistedQuery.queryItemValue(QStringLiteral("static")), QStringLiteral("true"));
    QVERIFY(service.resolvePlaybackUrl(persisted).isEmpty()); // 没有服务器会话不能还原

    const QString plex =
        QStringLiteral("http://p:32400/library/parts/1/file.mkv?download=1&X-Plex-Token=abc");
    QUrlQuery plexQuery{QUrl(service.canonicalPersistUrl(plex))};
    QCOMPARE(plexQuery.queryItemValue(QStringLiteral("X-Plex-Token")),
             QStringLiteral("PALUNE_TOKEN"));
    QCOMPARE(plexQuery.queryItemValue(QStringLiteral("download")), QStringLiteral("1"));

    QCOMPARE(service.canonicalPersistUrl(QStringLiteral("/local/file.mkv")),
             QStringLiteral("/local/file.mkv"));
    QCOMPARE(service.canonicalPersistUrl(QStringLiteral("file:///C:/v.mp4")),
             QStringLiteral("file:///C:/v.mp4"));
    QCOMPARE(service.canonicalPersistUrl(QString()), QString());
    QCOMPARE(service.resolvePlaybackUrl(QStringLiteral("http://h/x?api_key=real")),
             QStringLiteral("http://h/x?api_key=real"));
}

// 异步入口的同步拒绝分支：不支持的类型不启动工作线程。
void TestMediaServer::mediaServiceAsyncRejectsUnsupported()
{
    MediaLibraryService service;
    QSignalSpy busySpy(&service, &MediaLibraryService::serverBusyChanged);

    service.testServerConnectionAsync(QStringLiteral("smb"), QStringLiteral("http://127.0.0.1:1"),
                                      QStringLiteral("u"), QStringLiteral("s"),
                                      QStringLiteral("password"));
    QVERIFY(service.serverFailed());
    QVERIFY(!service.serverBusy());
    QVERIFY(service.serverStatus().contains(QStringLiteral("不支持的服务器类型")));

    service.saveServerConnectionAsync(QStringLiteral("smb"), QStringLiteral("http://127.0.0.1:1"),
                                      QStringLiteral("u"), QStringLiteral("s"),
                                      QStringLiteral("password"));
    QVERIFY(service.serverStatus().contains(QStringLiteral("不支持的服务器类型")));
    QCOMPARE(busySpy.count(), 0);
}

// 同步连接：测试不落配置、保存才落会话；同一台重存不新增配置、别名不丢。
void TestMediaServer::mediaServiceSyncConnectAndAdopt()
{
    QTemporaryDir config;
    QTemporaryDir secrets;
    QVERIFY(config.isValid());
    QVERIFY(secrets.isValid());
    ConfigDirOverride configGuard(config.path());
    CredentialDirOverride credentialGuard(secrets.path());

    MockServer server;
    QVERIFY(server.start());
    server.setHandler(jellyfinOkHandler(QStringLiteral("movie-1"), QStringLiteral("迷宫")));

    Settings settings(config.path() + QStringLiteral("/settings.toml"));
    MediaLibraryService service;
    service.setSettings(&settings);
    service.load();

    const QString url = server.base().toString();
    // 不支持的类型：两个入口都要显式拒绝，且不落配置。
    QVERIFY(!service.testServerConnection(QStringLiteral("smb"), url, QStringLiteral("alice"),
                                          QStringLiteral("pw"), QStringLiteral("password")));
    QVERIFY(service.serverFailed());
    QVERIFY(service.serverStatus().contains(QStringLiteral("不支持的服务器类型")));
    QVERIFY(!service.saveServerConnection(QStringLiteral("smb"), url, QStringLiteral("alice"),
                                          QStringLiteral("pw"), QStringLiteral("password")));
    QCOMPARE(service.serverProfiles().size(), 0);

    // 测试连接成功：只报告，不写配置。
    QVERIFY2(service.testServerConnection(QStringLiteral("jellyfin"), url, QStringLiteral("alice"),
                                          QStringLiteral("pw"), QStringLiteral("password")),
             qPrintable(service.serverStatus()));
    QVERIFY(service.serverStatus().contains(QStringLiteral("连接成功")));
    QVERIFY(!service.serverFailed());
    QCOMPARE(service.serverProfiles().size(), 0);

    // 401 归到「认证失败」，不能混成「无法连接」。
    server.setHandler([](const MockServer::Record &) { return failure(401); });
    QVERIFY(!service.testServerConnection(QStringLiteral("jellyfin"), url, QStringLiteral("alice"),
                                          QStringLiteral("bad"), QStringLiteral("password")));
    QVERIFY2(service.serverStatus().startsWith(QStringLiteral("认证失败")),
             qPrintable(service.serverStatus()));

    // 保存成功：配置、凭据、会话、条目一次到位。
    server.setHandler(jellyfinOkHandler(QStringLiteral("movie-1"), QStringLiteral("迷宫")));
    QVERIFY2(service.saveServerConnection(QStringLiteral("jellyfin"), url, QStringLiteral("alice"),
                                          QStringLiteral("pw"), QStringLiteral("password")),
             qPrintable(service.serverStatus()));
    QCOMPARE(service.serverProfiles().size(), 1);
    QVERIFY(!service.serverProfileId().isEmpty());
    QTRY_VERIFY_WITH_TIMEOUT(service.itemCount() == 1, 15000);
    QTRY_VERIFY_WITH_TIMEOUT(!service.serverBusy(), 15000);
    QVERIFY2(service.serverStatus().startsWith(QStringLiteral("已连接")),
             qPrintable(service.serverStatus()));

    const QString profileId = service.serverProfileId();
    QVERIFY(!profileId.isEmpty());
    QVERIFY(service.setServerAlias(profileId, QStringLiteral("客厅")));

    // 同一台重存：配置条目不增、别名沿用、会话沿用（条目不清空）。
    QVERIFY2(service.saveServerConnection(QStringLiteral("jellyfin"), url, QStringLiteral("alice"),
                                          QStringLiteral("pw"), QStringLiteral("password")),
             qPrintable(service.serverStatus()));
    QCOMPARE(service.serverProfiles().size(), 1);
    const QVariantMap profile = service.serverProfiles().at(0).toMap();
    QCOMPARE(profile.value(QStringLiteral("alias")).toString(), QStringLiteral("客厅"));
    QVERIFY(service.itemCount() >= 1);
    QTRY_VERIFY_WITH_TIMEOUT(!service.serverBusy(), 15000);
}

// 异步入口：测试与保存都要在后台认证，busy 期间重复点击必须丢弃。
void TestMediaServer::mediaServiceAsyncConnect()
{
    QTemporaryDir config;
    QTemporaryDir secrets;
    QVERIFY(config.isValid());
    QVERIFY(secrets.isValid());
    ConfigDirOverride configGuard(config.path());
    CredentialDirOverride credentialGuard(secrets.path());

    MockServer server;
    QVERIFY(server.start());
    server.setHandler(jellyfinOkHandler(QStringLiteral("movie-1"), QStringLiteral("迷宫")));

    Settings settings(config.path() + QStringLiteral("/settings.toml"));
    MediaLibraryService service;
    service.setSettings(&settings);
    service.load();

    const QString url = server.base().toString();

    // 测试连接：成功只报告，不落配置。
    service.testServerConnectionAsync(QStringLiteral("jellyfin"), url, QStringLiteral("alice"),
                                      QStringLiteral("pw"), QStringLiteral("password"));
    QVERIFY(service.serverBusy());
    QTRY_VERIFY_WITH_TIMEOUT(!service.serverBusy(), 15000);
    QVERIFY2(service.serverStatus().contains(QStringLiteral("连接成功")),
             qPrintable(service.serverStatus()));
    QCOMPARE(service.serverProfiles().size(), 0);

    // 不可达与 500 都算「无法连接」，与认证失败分开。
    server.setHandler([](const MockServer::Record &) { return failure(500); });
    service.testServerConnectionAsync(QStringLiteral("jellyfin"), url, QStringLiteral("alice"),
                                      QStringLiteral("pw"), QStringLiteral("password"));
    QTRY_VERIFY_WITH_TIMEOUT(!service.serverBusy(), 15000);
    QVERIFY2(service.serverStatus().contains(QStringLiteral("HTTP 500")),
             qPrintable(service.serverStatus()));
    QVERIFY(service.serverFailed());

    // 保存：busy 期间再点测试连接必须被丢弃（状态仍停在「正在保存并连接…」）。
    server.setHandler(jellyfinOkHandler(QStringLiteral("movie-1"), QStringLiteral("迷宫")));
    service.saveServerConnectionAsync(QStringLiteral("jellyfin"), url, QStringLiteral("alice"),
                                      QStringLiteral("pw"), QStringLiteral("password"));
    QVERIFY(service.serverBusy());
    service.testServerConnectionAsync(QStringLiteral("jellyfin"), url, QStringLiteral("alice"),
                                      QStringLiteral("pw"), QStringLiteral("password"));
    QCOMPARE(service.serverStatus(), QStringLiteral("正在保存并连接…"));

    QTRY_VERIFY_WITH_TIMEOUT(service.serverProfiles().size() == 1, 15000);
    QTRY_VERIFY_WITH_TIMEOUT(service.itemCount() == 1, 15000);
    QTRY_VERIFY_WITH_TIMEOUT(!service.serverBusy(), 15000);
    QVERIFY2(service.serverStatus().contains(QStringLiteral("已连接")),
             qPrintable(service.serverStatus()));
}

// 运行期写进来的配置没有内存会话时，selectServerProfile 要按凭据重建这一台。
void TestMediaServer::mediaServiceRestoresProfileWithoutSession()
{
    QTemporaryDir config;
    QTemporaryDir secrets;
    QVERIFY(config.isValid());
    QVERIFY(secrets.isValid());
    ConfigDirOverride configGuard(config.path());
    CredentialDirOverride credentialGuard(secrets.path());
    const QString serviceName =
        QStringLiteral("PaluneRestoreTest-%1").arg(QCoreApplication::applicationPid());
    CredentialServiceOverride credentials(serviceName);

    MockServer server;
    QVERIFY(server.start());
    server.setHandler(jellyfinOkHandler(QStringLiteral("movie-9"), QStringLiteral("还原")));

    Settings settings(config.path() + QStringLiteral("/settings.toml"));
    MediaLibraryService service;
    service.setSettings(&settings);
    service.load();

    const QString profileId = QStringLiteral("jf-restored");
    const QJsonArray profiles{QJsonObject{
        {QStringLiteral("id"), profileId},
        {QStringLiteral("kind"), QStringLiteral("jellyfin")},
        {QStringLiteral("url"), server.base().toString()},
        {QStringLiteral("userId"), QStringLiteral("user-1")},
        {QStringLiteral("account"), QStringLiteral("alice")},
        {QStringLiteral("authMode"), QStringLiteral("password")},
    }};
    settings.setValue(QStringLiteral("media.servers"), profilesToJson(profiles));
    QVERIFY(settings.save());

    // 未知配置直接拒绝。
    QVERIFY(!service.selectServerProfile(QStringLiteral("no-such-profile")));
    QVERIFY(service.serverStatus().contains(QStringLiteral("服务器配置不存在")));

    // 有配置但凭据缺失：不能假装连上。
    QVERIFY(!service.selectServerProfile(profileId));
    QVERIFY2(service.serverStatus().contains(QStringLiteral("缺少凭据")),
             qPrintable(service.serverStatus()));

    // 旧版单条凭据仍在时按回退规则补上，再重建会话并拉条目。
    QVERIFY(credential::write(serviceName, QStringLiteral("media-server"),
                              QStringLiteral("tok-restored")));
    QVERIFY2(service.selectServerProfile(profileId), qPrintable(service.serverStatus()));
    QCOMPARE(service.serverProfileId(), profileId);
    QCOMPARE(service.serverUser(), QStringLiteral("user-1"));
    QTRY_VERIFY_WITH_TIMEOUT(service.itemCount() == 1, 15000);
    QVERIFY2(service.serverStatus().contains(QStringLiteral("已连接")),
             qPrintable(service.serverStatus()));
}

// Plex PIN 登录全流程：创建 PIN → 轮询拿 token → 发现服务器 → 选中保存落会话。
void TestMediaServer::mediaServicePlexPinLoginFlow()
{
    QTemporaryDir config;
    QTemporaryDir secrets;
    QVERIFY(config.isValid());
    QVERIFY(secrets.isValid());
    ConfigDirOverride configGuard(config.path());
    CredentialDirOverride credentialGuard(secrets.path());

    MockServer media;
    QVERIFY(media.start());
    media.setHandler([](const MockServer::Record &record) {
        const QString path = pathOf(record);
        if (path == QStringLiteral("/identity"))
            return okXml(plexIdentityXml(QStringLiteral("1.41.0")));
        if (path == QStringLiteral("/library/sections"))
            return okXml(plexSectionsXml());
        if (path == QStringLiteral("/library/sections/1/all"))
            return okXml(plexMoviesXml());
        return okJson(QJsonObject{});
    });

    MockServer tv;
    QVERIFY(tv.start());
    tv.setHandler([&media](const MockServer::Record &record) {
        const QString path = pathOf(record);
        if (record.verb == "POST" && path == QStringLiteral("/api/v2/pins"))
            return okJson(QJsonObject{{QStringLiteral("id"), 77},
                                      {QStringLiteral("code"), QStringLiteral("c0de")}});
        if (path == QStringLiteral("/api/v2/pins/77"))
            return okJson(QJsonObject{{QStringLiteral("authToken"),
                                       QStringLiteral("plex-account-token")}});
        if (path == QStringLiteral("/api/v2/resources"))
            return okJson(QJsonArray{QJsonObject{
                {QStringLiteral("provides"), QStringLiteral("server")},
                {QStringLiteral("name"), QStringLiteral("home")},
                {QStringLiteral("clientIdentifier"), QStringLiteral("cid-1")},
                {QStringLiteral("connections"),
                 QJsonArray{QJsonObject{{QStringLiteral("uri"), media.base().toString()},
                                        {QStringLiteral("local"), true}}}}}});
        return failure(404);
    });
    PlexTvOverride tvGuard(tv.base());

    Settings settings(config.path() + QStringLiteral("/settings.toml"));
    MediaLibraryService service;
    service.setSettings(&settings);
    service.load();

    QSignalSpy authSpy(&service, &MediaLibraryService::plexAuthChanged);
    service.startPlexPinLogin();
    QVERIFY(service.plexAuthBusy());
    service.startPlexPinLogin(); // 已在登录中：直接丢弃，不叠加轮询
    QVERIFY(service.plexAuthBusy());
    QTRY_VERIFY_WITH_TIMEOUT(!service.plexAuthBusy(), 20000);
    QVERIFY2(service.plexAuthStatus().contains(QStringLiteral("已发现 1 台服务器")),
             qPrintable(service.plexAuthStatus()));
    QCOMPARE(service.plexServers().size(), 1);
    QVERIFY(authSpy.count() >= 2); // 创建中 → 已发现

    // 授权页可以重新打开（地址已缓存），不应崩。
    service.reopenPlexAuthPage();

    // 选中第 0 台：保存并连接，条目落进媒体库。
    service.savePlexServer(0);
    QVERIFY(service.plexAuthStatus().contains(QStringLiteral("正在保存")));
    QTRY_VERIFY_WITH_TIMEOUT(service.serverProfiles().size() == 1, 20000);
    QCOMPARE(service.serverProfiles().at(0).toMap().value(QStringLiteral("kind")).toString(),
             QStringLiteral("plex"));
    QTRY_VERIFY_WITH_TIMEOUT(service.itemCount() == 2, 20000);
    QVERIFY2(service.serverStatus().startsWith(QStringLiteral("已连接")),
             qPrintable(service.serverStatus()));

    QTRY_VERIFY_WITH_TIMEOUT(!service.serverBusy(), 20000);
}

// 本地观看历史在服务层的透传：记录、看完、清除与 key 脱敏。
void TestMediaServer::mediaServiceWatchHistoryDelegation()
{
    QTemporaryDir config;
    QVERIFY(config.isValid());
    ConfigDirOverride guard(config.path());

    MediaLibraryService service;
    const QString url = QStringLiteral("http://127.0.0.1:8096/videos/1/stream?api_key=secret-1");
    QCOMPARE(service.watchHistoryCount(), 0);
    QCOMPARE(service.localResumeSeconds(url), 0.0);
    QVERIFY(!service.watched(url));
    QCOMPARE(service.clearWatchHistory(), 0); // 空历史清空是 0，不是错误

    QCOMPARE(service.remoteResumePosition(url), -1.0); // 没有会话时不给续播

    service.recordWatchProgress(url, 42.0, 600.0);
    QCOMPARE(service.watchHistoryCount(), 1);
    QVERIFY(qAbs(service.localResumeSeconds(url) - 42.0) < 0.001);
    // 换个 token 也要命中同一条：落盘 key 已把 api_key 脱敏。
    QVERIFY(qAbs(service.localResumeSeconds(
                     QStringLiteral("http://127.0.0.1:8096/videos/1/stream?api_key=other"))
                 - 42.0)
            < 0.001);

    service.recordWatchProgress(QString(), 10.0, 100.0); // 空路径不记
    QCOMPARE(service.watchHistoryCount(), 1);

    service.markWatched(url);
    QVERIFY(service.watched(url));
    service.flushWatchHistory();
    QCOMPARE(service.clearWatchHistory(), 1);
    QCOMPARE(service.watchHistoryCount(), 0);
}

// ---------------------------------------------------------------- CredentialStore

void TestMediaServer::credentialStoreRoundTrip()
{
#if defined(Q_OS_MACOS)
    // 无头 CI 的钥匙串未解锁，读/写会返回交互受限；macOS/Linux 凭据已在
    // docs/manual-acceptance.md §3 列为人工验收项。
    QSKIP("macOS 钥匙串在无头 CI 下不可用，转人工验收");
#endif
    QVERIFY(credential::supported());

    // 测试专用 target 名：绝不触碰 Palune/media-server 这条真实凭据。
    const QString service = QStringLiteral("PaluneUnitTest-%1")
                                .arg(QCoreApplication::applicationPid());
    const QString account = QStringLiteral("media-server-unit");
    CredentialCleanup cleanup(service, account);

    QString error;
    QVERIFY(credential::read(service, account, &error).isEmpty());
    QVERIFY(error.isEmpty()); // 不存在不算错误

    if (!credential::write(service, account, QStringLiteral("secret-1"), &error))
        QSKIP("本机系统凭据存储不可用，跳过写读验证");
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(credential::read(service, account, &error), QStringLiteral("secret-1"));
    QCOMPARE(credential::read(service, account, nullptr), QStringLiteral("secret-1"));

    // 覆盖写：更长的密钥，验证字节长度处理
    const QString longer = QStringLiteral("secret-") + QString(200, QLatin1Char('x'));
    QVERIFY(credential::write(service, account, longer));
    QCOMPARE(credential::read(service, account), longer);

    QVERIFY(credential::remove(service, account, &error));
    QVERIFY(credential::read(service, account).isEmpty());
    // 重复删除按成功处理（目标状态已达成）
    QVERIFY(credential::remove(service, account));
}

void TestMediaServer::credentialStoreValidation()
{
#if defined(Q_OS_MACOS)
    // macOS 对“条目不存在”返回 errSecItemNotFound，与 Win/Linux 的空串语义不同；
    // 无头 CI 无法复现真实钥匙串行为，转人工验收。
    QSKIP("macOS 钥匙串在无头 CI 下不可用，转人工验收");
#endif
    QString error;
    QVERIFY(credential::read(QString(), QStringLiteral("account"), &error).isEmpty());
    QCOMPARE(error, QStringLiteral("凭据服务名或账户为空"));

    error.clear();
    QVERIFY(credential::read(QStringLiteral("service"), QString(), &error).isEmpty());
    QCOMPARE(error, QStringLiteral("凭据服务名或账户为空"));

    error.clear();
    QVERIFY(!credential::write(QString(), QStringLiteral("account"), QStringLiteral("s"), &error));
    QCOMPARE(error, QStringLiteral("凭据服务名或账户为空"));

    error.clear();
    QVERIFY(!credential::write(QStringLiteral("service"), QString(), QStringLiteral("s"), &error));
    QCOMPARE(error, QStringLiteral("凭据服务名或账户为空"));

    error.clear();
    QVERIFY(!credential::remove(QString(), QStringLiteral("account"), &error));
    QCOMPARE(error, QStringLiteral("凭据服务名或账户为空"));

    error.clear();
    QVERIFY(!credential::remove(QStringLiteral("service"), QString(), &error));
    QCOMPARE(error, QStringLiteral("凭据服务名或账户为空"));

    // error 为空指针时同样安全
    QVERIFY(credential::read(QString(), QString(), nullptr).isEmpty());
    QVERIFY(!credential::write(QString(), QString(), QString(), nullptr));
    QVERIFY(!credential::remove(QString(), QString(), nullptr));

    // 不存在的条目：空串且不报错
    error.clear();
    const QString missing = QStringLiteral("PaluneUnitTest-missing-%1")
                                .arg(QCoreApplication::applicationPid());
    QVERIFY(credential::read(missing, QStringLiteral("x"), &error).isEmpty());
    QVERIFY(error.isEmpty());
}

QTEST_GUILESS_MAIN(TestMediaServer)
#include "tst_media_server.moc"

