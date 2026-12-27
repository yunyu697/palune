#include "window/TaskbarThumbs.h"

#include "diag/Log.h"

#include <QCoreApplication>
#include <QWindow>
#include <QtGlobal>

#if defined(Q_OS_WIN)
#include <windows.h>
#include <shobjidl.h>
#include <objbase.h>

#include <QImage>
#include <QPainter>
#include <QPainterPath>
#endif

namespace palune {

namespace {
const int kOrder[3] = {TaskbarThumbs::PrevEpisode, TaskbarThumbs::PlayPause,
                       TaskbarThumbs::NextEpisode};
}

const int *TaskbarThumbs::buttonOrder()
{
    return kOrder;
}

TaskbarThumbs::TaskbarThumbs(QObject *parent)
    : QObject(parent)
{
}

TaskbarThumbs::~TaskbarThumbs()
{
    release();
}

#if defined(Q_OS_WIN)

namespace {

// 图标一律手绘几何图形，不读 svg：
// 出包是「安装树 + PE 导入表」两条门禁，多一个 imageformat 插件就多一条运行时依赖；
// 而这里要的只是 32px 的三角与竖条，没有任何理由让任务栏按钮去依赖资源渲染链路。
using GlyphDraw = void (*)(QPainter &, const QRectF &, const QColor &);

QImage drawGlyph(GlyphDraw draw, const QColor &color)
{
    constexpr int kSize = 32;
    QImage img(kSize, kSize, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    draw(p, QRectF(6, 6, kSize - 12, kSize - 12), color);
    p.end();
    return img;
}

HBITMAP bitmapFromImage(const QImage &source)
{
    const QImage img = source.convertToFormat(QImage::Format_ARGB32);
    BITMAPV5HEADER bi{};
    bi.bV5Size = sizeof(bi);
    bi.bV5Width = img.width();
    bi.bV5Height = -img.height(); // 负高度 = 自上而下，与 QImage 行序一致
    bi.bV5Planes = 1;
    bi.bV5BitCount = 32;
    bi.bV5Compression = BI_BITFIELDS;
    bi.bV5RedMask = 0x00FF0000;
    bi.bV5GreenMask = 0x0000FF00;
    bi.bV5BlueMask = 0x000000FF;
    bi.bV5AlphaMask = 0xFF000000;
    void *bits = nullptr;
    HDC hdc = GetDC(nullptr);
    HBITMAP hbmp = CreateDIBSection(hdc, reinterpret_cast<BITMAPINFO *>(&bi), DIB_RGB_COLORS,
                                    &bits, nullptr, 0);
    ReleaseDC(nullptr, hdc);
    if (!hbmp || !bits)
        return nullptr;
    memcpy(bits, img.constBits(), size_t(img.sizeInBytes()));
    return hbmp;
}

HICON iconFromImage(const QImage &img)
{
    HBITMAP color = bitmapFromImage(img);
    if (!color)
        return nullptr;
    HBITMAP mask = CreateBitmap(img.width(), img.height(), 1, 1, nullptr);
    ICONINFO ii{};
    ii.fIcon = TRUE;
    ii.hbmColor = color;
    ii.hbmMask = mask;
    HICON icon = CreateIconIndirect(&ii);
    DeleteObject(color);
    if (mask)
        DeleteObject(mask);
    return icon;
}

void drawPlay(QPainter &p, const QRectF &box, const QColor &color)
{
    QPainterPath path;
    path.moveTo(box.left() + box.width() * 0.10, box.top());
    path.lineTo(box.right(), box.center().y());
    path.lineTo(box.left() + box.width() * 0.10, box.bottom());
    path.closeSubpath();
    p.fillPath(path, color);
}

void drawPause(QPainter &p, const QRectF &box, const QColor &color)
{
    const qreal w = box.width() * 0.28;
    p.fillRect(QRectF(box.left() + box.width() * 0.10, box.top(), w, box.height()), color);
    p.fillRect(QRectF(box.right() - box.width() * 0.10 - w, box.top(), w, box.height()), color);
}

void drawPrev(QPainter &p, const QRectF &box, const QColor &color)
{
    // 「|◀◀」：左缘一条竖线 + 两个朝左的三角。
    p.fillRect(QRectF(box.left(), box.top(), box.width() * 0.14, box.height()), color);
    QPainterPath path;
    const qreal triW = box.width() * 0.40;
    path.moveTo(box.left() + box.width() * 0.22 + triW, box.top());
    path.lineTo(box.left() + box.width() * 0.22, box.center().y());
    path.lineTo(box.left() + box.width() * 0.22 + triW, box.bottom());
    path.closeSubpath();
    path.moveTo(box.right(), box.top());
    path.lineTo(box.right() - triW, box.center().y());
    path.lineTo(box.right(), box.bottom());
    path.closeSubpath();
    p.fillPath(path, color);
}

void drawNext(QPainter &p, const QRectF &box, const QColor &color)
{
    // 「▶▶|」：上一集的镜像。
    p.fillRect(QRectF(box.right() - box.width() * 0.14, box.top(), box.width() * 0.14,
                      box.height()),
               color);
    QPainterPath path;
    const qreal triW = box.width() * 0.40;
    path.moveTo(box.right() - box.width() * 0.22 - triW, box.top());
    path.lineTo(box.right() - box.width() * 0.22, box.center().y());
    path.lineTo(box.right() - box.width() * 0.22 - triW, box.bottom());
    path.closeSubpath();
    path.moveTo(box.left(), box.top());
    path.lineTo(box.left() + triW, box.center().y());
    path.lineTo(box.left(), box.bottom());
    path.closeSubpath();
    p.fillPath(path, color);
}

// 任务栏缩略图按钮的图标随系统任务栏底色反转：浅色任务栏上用深色图形，
// 深色任务栏上用浅色图形。读不到按浅色（Windows 11 默认深色任务栏）。
QColor thumbnailGlyphColor()
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", 0,
                      KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) {
        return QColor(240, 240, 240);
    }
    DWORD light = 1;
    DWORD size = sizeof(light);
    const LSTATUS st = RegQueryValueExW(key, L"SystemUsesLightTheme", nullptr, nullptr,
                                        reinterpret_cast<LPBYTE>(&light), &size);
    RegCloseKey(key);
    if (st != ERROR_SUCCESS)
        return QColor(240, 240, 240);
    return light ? QColor(32, 32, 32) : QColor(240, 240, 240);
}

} // namespace

bool TaskbarThumbs::install(QWindow *window)
{
    if (m_installed)
        return true;
    if (!window)
        return false;

    HWND hwnd = reinterpret_cast<HWND>(window->winId());
    if (!hwnd)
        return false;

    if (!m_comInitialized) {
        const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) {
            Log::info(QStringLiteral("任务栏缩略图按钮不可用：COM 初始化失败 0x%1")
                          .arg(quint32(hr), 8, 16, QLatin1Char('0')));
            return false;
        }
        m_comInitialized = true;
    }

    auto **taskbarSlot = reinterpret_cast<ITaskbarList3 **>(&m_taskbar);
    if (!*taskbarSlot) {
        const HRESULT hr = CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER,
                                            IID_ITaskbarList3,
                                            reinterpret_cast<void **>(taskbarSlot));
        if (FAILED(hr) || !*taskbarSlot) {
            Log::info(QStringLiteral("任务栏缩略图按钮不可用：ITaskbarList3 创建失败 0x%1")
                          .arg(quint32(hr), 8, 16, QLatin1Char('0')));
            return false;
        }
        if (FAILED((*taskbarSlot)->HrInit())) {
            Log::info(QStringLiteral("任务栏缩略图按钮不可用：HrInit 失败"));
            release();
            return false;
        }
    }

    const QColor glyph = thumbnailGlyphColor();
    auto **prevSlot = reinterpret_cast<HICON *>(&m_prevIcon);
    auto **playSlot = reinterpret_cast<HICON *>(&m_playIcon);
    auto **pauseSlot = reinterpret_cast<HICON *>(&m_pauseIcon);
    auto **nextSlot = reinterpret_cast<HICON *>(&m_nextIcon);
    if (!*prevSlot)
        *prevSlot = iconFromImage(drawGlyph(&drawPrev, glyph));
    if (!*playSlot)
        *playSlot = iconFromImage(drawGlyph(&drawPlay, glyph));
    if (!*pauseSlot)
        *pauseSlot = iconFromImage(drawGlyph(&drawPause, glyph));
    if (!*nextSlot)
        *nextSlot = iconFromImage(drawGlyph(&drawNext, glyph));

    const auto tip = [](const char *text) {
        return QCoreApplication::translate("TaskbarThumbs", text);
    };

    THUMBBUTTON buttons[3]{};
    const HICON icons[3] = {*prevSlot, m_playing ? *pauseSlot : *playSlot, *nextSlot};
    const QString tips[3] = {tip("上一集"), tip("播放/暂停"), tip("下一集")};
    for (int i = 0; i < 3; ++i) {
        buttons[i].dwMask = THB_ICON | THB_TOOLTIP | THB_FLAGS;
        buttons[i].dwFlags = THBF_ENABLED;
        buttons[i].iId = UINT(kOrder[i]);
        buttons[i].hIcon = icons[i];
        const QString &text = tips[i];
        const int len = qMin(int(std::size(buttons[i].szTip)) - 1, text.size());
        std::memcpy(buttons[i].szTip, text.utf16(), size_t(len) * sizeof(wchar_t));
        buttons[i].szTip[len] = L'\0';
    }

    const HRESULT hr = (*taskbarSlot)->ThumbBarAddButtons(hwnd, 3, buttons);
    if (FAILED(hr)) {
        // 任务栏被隐藏（自动隐藏且未悬停）、系统过旧、或窗口还没出现在任务栏里：
        // 这不是错误路径，功能就是没有。记一条 info，界面不提示。
        Log::info(QStringLiteral("任务栏缩略图按钮未挂上：ThumbBarAddButtons 0x%1")
                      .arg(quint32(hr), 8, 16, QLatin1Char('0')));
        release();
        return false;
    }

    m_hwnd = hwnd;
    m_installed = true;
    Log::info(QStringLiteral("任务栏缩略图按钮已挂上：上一集 / 播放暂停 / 下一集"));
    return true;
}

void TaskbarThumbs::setPlaying(bool playing)
{
    m_playing = playing;
    if (!m_installed || !m_taskbar || !m_hwnd)
        return;
    auto *taskbar = reinterpret_cast<ITaskbarList3 *>(m_taskbar);
    THUMBBUTTON button{};
    button.dwMask = THB_ICON;
    button.iId = UINT(PlayPause);
    button.hIcon = playing ? reinterpret_cast<HICON>(m_pauseIcon)
                           : reinterpret_cast<HICON>(m_playIcon);
    taskbar->ThumbBarUpdateButtons(reinterpret_cast<HWND>(m_hwnd), 1, &button);
}

bool TaskbarThumbs::handleCommand(unsigned int id, unsigned int code)
{
    // THBN_CLICKED 由 shell 发回，不是自定义码；窗口子类过程原样转进来。
    if (!m_installed || code != THBN_CLICKED)
        return false;
    if (id != UINT(PrevEpisode) && id != UINT(PlayPause) && id != UINT(NextEpisode))
        return false;
    Log::info(QStringLiteral("任务栏缩略图按钮点击：id=%1").arg(id));
    emit buttonClicked(int(id));
    return true;
}

void TaskbarThumbs::release()
{
    auto **taskbarSlot = reinterpret_cast<ITaskbarList3 **>(&m_taskbar);
    if (*taskbarSlot) {
        (*taskbarSlot)->Release();
        *taskbarSlot = nullptr;
    }
    auto destroyIcon = [](void *&slot) {
        if (slot) {
            DestroyIcon(reinterpret_cast<HICON>(slot));
            slot = nullptr;
        }
    };
    destroyIcon(m_prevIcon);
    destroyIcon(m_playIcon);
    destroyIcon(m_pauseIcon);
    destroyIcon(m_nextIcon);
    m_hwnd = nullptr;
    m_installed = false;
}

#else

bool TaskbarThumbs::install(QWindow *window)
{
    Q_UNUSED(window)
    return false;
}

void TaskbarThumbs::setPlaying(bool playing)
{
    m_playing = playing;
}

bool TaskbarThumbs::handleCommand(unsigned int id, unsigned int code)
{
    Q_UNUSED(id)
    Q_UNUSED(code)
    return false;
}

void TaskbarThumbs::release() {}

#endif

} // namespace palune