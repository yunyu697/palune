#include "SystemMediaControls.h"

#include "SystemMediaControls_p.h"

namespace palune {

// facade：只管状态、信号与错误兜底。三个平台的系统调用都在
// SystemMediaControls_{win.cpp,mac.mm,linux.cpp} 里，这里一行平台代码都不写。
SystemMediaControls::SystemMediaControls(QObject *parent)
    : QObject(parent)
    , d(createSmcBackend())
{
    if (!d)
        return;

    d->context = this;
    d->onButton = [this](const QString &button) { handleButton(button); };
    d->onSeek = [this](double seconds) {
        if (!m_enabled)
            return;
        emit seekRequested(seconds);
    };
    d->onOpenUri = [this](const QString &uri) {
        if (!m_enabled)
            return;
        emit openUriRequested(uri);
    };
    d->onVolume = [this](double volume) {
        if (!m_enabled)
            return;
        m_volume = qBound(0.0, volume, 1.0);
        emit volumeRequested(m_volume);
    };
}

SystemMediaControls::~SystemMediaControls()
{
    // 后端析构里撤掉系统回调：回调捕获了 this，对象销毁后再被系统叫到就是野指针。
    delete d;
    d = nullptr;
}

bool SystemMediaControls::available()
{
    return smcBackendAvailable();
}

QString SystemMediaControls::backendName()
{
    if (!smcBackendAvailable())
        return QStringLiteral("none");
    SmcBackend *probe = createSmcBackend();
    if (!probe)
        return QStringLiteral("none");
    const QString name = probe->name();
    delete probe;
    return name;
}

bool SystemMediaControls::attach(quintptr hwnd)
{
    if (!d) {
        m_attached = false;
        return false;
    }
    m_attached = d->attach(hwnd);
    if (m_attached)
        pushAll();
    return m_attached;
}

void SystemMediaControls::detach()
{
    if (d)
        d->detach();
    m_attached = false;
}

void SystemMediaControls::setEnabled(bool on)
{
    if (on == m_enabled)
        return;
    m_enabled = on;
    if (d)
        d->setEnabled(on);
    pushAll();
}

void SystemMediaControls::setMetadata(const QString &title, const QString &subtitle)
{
    if (title == m_title && subtitle == m_subtitle)
        return;
    m_title = title;
    m_subtitle = subtitle;
    pushAll();
}

void SystemMediaControls::setState(State state)
{
    if (state == m_state)
        return;
    m_state = state;
    pushAll();
}

void SystemMediaControls::setTimeline(double positionSec, double durationSec)
{
    m_position = positionSec > 0.0 ? positionSec : 0.0;
    m_duration = durationSec > 0.0 ? durationSec : 0.0;
    pushAll();
}

void SystemMediaControls::setCapabilities(bool canNext, bool canPrev)
{
    if (canNext == m_canNext && canPrev == m_canPrev)
        return;
    m_canNext = canNext;
    m_canPrev = canPrev;
    pushAll();
}

void SystemMediaControls::setVolume(double volume01)
{
    const double clamped = qBound(0.0, volume01, 1.0);
    if (qFuzzyCompare(clamped, m_volume))
        return;
    m_volume = clamped;
    pushAll();
}

void SystemMediaControls::pushAll()
{
    if (!d)
        return;
    SmcSnapshot snapshot;
    snapshot.enabled = m_enabled;
    snapshot.title = m_title;
    snapshot.subtitle = m_subtitle;
    snapshot.state = m_state;
    snapshot.position = m_position;
    snapshot.duration = m_duration;
    snapshot.canNext = m_canNext;
    snapshot.canPrev = m_canPrev;
    snapshot.volume = m_volume;
    d->apply(snapshot);
}

void SystemMediaControls::handleButton(const QString &button)
{
    if (!m_enabled)
        return;
    if (button == QLatin1String("playPause"))
        emit playPauseRequested();
    else if (button == QLatin1String("play"))
        emit playRequested();
    else if (button == QLatin1String("pause"))
        emit pauseRequested();
    else if (button == QLatin1String("stop"))
        emit stopRequested();
    else if (button == QLatin1String("next"))
        emit nextRequested();
    else if (button == QLatin1String("previous"))
        emit previousRequested();
}

void SystemMediaControls::pressForTest(const QString &button)
{
    handleButton(button);
}

void SystemMediaControls::requestSeekForTest(double seconds)
{
    if (!m_enabled)
        return;
    emit seekRequested(seconds);
}

bool SystemMediaControls::dispatchSystemButton(const QString &button)
{
    if (!d || !m_attached || !m_enabled)
        return false;
    return d->dispatchSystemButton(button);
}

QString SystemMediaControls::lastDispatchError() const
{
    return d ? d->lastError() : QString();
}

QString SystemMediaControls::diagnostics() const
{
    return d ? d->diagnostics() : QString();
}

SystemMediaControls::Readback SystemMediaControls::readback(bool systemSide, int timeoutMs) const
{
    Readback rb;
    rb.available = available();
    rb.attached = m_attached;
    rb.enabled = m_enabled;
    rb.source = QStringLiteral("self");

    if (!d) {
        rb.error = QStringLiteral("当前平台不支持系统媒体控制");
        return rb;
    }
    if (!m_attached) {
        const QString error = d->lastError();
        rb.error = error.isEmpty() ? QStringLiteral("未绑定窗口") : error;
        return rb;
    }
    rb = d->readback(systemSide, timeoutMs);
    rb.available = true;
    rb.attached = true;
    rb.enabled = m_enabled;
    if (rb.source.isEmpty())
        rb.source = QStringLiteral("self");
    return rb;
}

} // namespace palune