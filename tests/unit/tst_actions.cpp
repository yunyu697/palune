#include <QtTest>

#include <QSignalSpy>

#include "ui/ActionRegistry.h"
#include "ui/TrackCycler.h"

using namespace palune;

namespace {

QVariantMap makeTrack(const QString &type, int id, bool selected,
                      const QString &title = QString(), const QString &lang = QString(),
                      const QString &codec = QString())
{
    QVariantMap track;
    track.insert(QStringLiteral("type"), type);
    track.insert(QStringLiteral("id"), id);
    track.insert(QStringLiteral("selected"), selected);
    if (!title.isEmpty())
        track.insert(QStringLiteral("title"), title);
    if (!lang.isEmpty())
        track.insert(QStringLiteral("lang"), lang);
    if (!codec.isEmpty())
        track.insert(QStringLiteral("codec"), codec);
    return track;
}

} // namespace

class TestActions : public QObject
{
    Q_OBJECT

private slots:
    void tableHasUniqueActions()
    {
        ActionRegistry registry;
        // 不写死动作总数：这条断言曾经是 `== 63`，1.6.0 加四个动作后清构建直接红，
        // 而本机因为 tst_actions.exe 没重链（旧 exe 里连旧注册表一起编进去了）反而全绿——
        // 写死数字既挡不住「动作丢了」，又会把「动作加了」误报成失败。
        // 真正该保证的是：表非空、id 唯一、每条都有中英文与三平台键位。
        QVERIFY(registry.count() > 0);
        QStringList ids;
        for (const QVariant &item : registry.actions()) {
            const QVariantMap entry = item.toMap();
            const QString id = entry.value(QStringLiteral("id")).toString();
            QVERIFY(!id.isEmpty());
            ids << id;
            QVERIFY(!entry.value(QStringLiteral("zh")).toString().isEmpty());
            QVERIFY(!entry.value(QStringLiteral("en")).toString().isEmpty());
            const QVariantMap keys = entry.value(QStringLiteral("keys")).toMap();
            QCOMPARE(keys.size(), 3);
            QVERIFY(keys.contains(QStringLiteral("windows")));
            QVERIFY(keys.contains(QStringLiteral("macos")));
            QVERIFY(keys.contains(QStringLiteral("linux")));
        }
        QCOMPARE(ids.size(), int(registry.actions().size()));
        QCOMPARE(ids.removeDuplicates(), 0);
    }

    void bindingsHaveNoConflicts()
    {
        ActionRegistry registry;
        QCOMPARE(registry.conflicts().size(), 0);
    }

    void platformKeySpecRewritesCommandModifier()
    {
        ActionRegistry registry;
        QCOMPARE(registry.keysFor(QStringLiteral("openFile"), QStringLiteral("windows")),
                 QStringLiteral("Ctrl+O"));
        QCOMPARE(registry.keysFor(QStringLiteral("openFile"), QStringLiteral("linux")),
                 QStringLiteral("Ctrl+O"));
        QCOMPARE(registry.keysFor(QStringLiteral("openFile"), QStringLiteral("macos")),
                 QStringLiteral("Meta+O"));
        QCOMPARE(registry.keysFor(QStringLiteral("exit"), QStringLiteral("macos")),
                 QStringLiteral("Meta+Q"));
        QVERIFY(registry.keysFor(QStringLiteral("doesNotExist"), QStringLiteral("windows")).isEmpty());
    }

    void everyActionResolvesFromItsKeySpec()
    {
        ActionRegistry registry;
        const QString platform = ActionRegistry::currentPlatform();
        for (const QVariant &item : registry.actions()) {
            const QVariantMap entry = item.toMap();
            const QString id = entry.value(QStringLiteral("id")).toString();
            const QString spec = entry.value(QStringLiteral("keys")).toMap()
                                     .value(platform).toString();
            if (spec.isEmpty())
                continue; // 队列清空/保存等动作默认不绑键
            int key = 0;
            int modifiers = 0;
            QVERIFY2(ActionRegistry::parseKeySpec(spec, &key, &modifiers), qPrintable(spec));
            QCOMPARE(registry.actionForKey(key, modifiers, platform), id);
        }
    }

    void unknownKeysAndPlatformsResolveToEmpty()
    {
        ActionRegistry registry;
        QVERIFY(registry.actionForKey(Qt::Key_unknown, Qt::NoModifier).isEmpty());
        QVERIFY(registry.actionForKey(Qt::Key_Space, Qt::NoModifier,
                                      QStringLiteral("beos")).isEmpty());
        QVERIFY(registry.actionForKey(Qt::Key_Return, Qt::NoModifier).isEmpty());
        // macOS 只认 Meta，Ctrl 组合不再命中。
        QVERIFY(registry.actionForKey(Qt::Key_O, Qt::ControlModifier,
                                      QStringLiteral("macos")).isEmpty());
        QCOMPARE(registry.actionForKey(Qt::Key_O, Qt::MetaModifier, QStringLiteral("macos")),
                 QStringLiteral("openFile"));
        QCOMPARE(registry.actionForKey(Qt::Key_Right, Qt::ShiftModifier),
                 QStringLiteral("seekForward60"));
        QCOMPARE(registry.actionForKey(Qt::Key_F11, Qt::NoModifier),
                 QStringLiteral("toggleFullscreen"));
        QCOMPARE(registry.actionForKey(Qt::Key_BracketLeft, Qt::NoModifier),
                 QStringLiteral("abLoopCycle"));
        QCOMPARE(registry.actionForKey(Qt::Key_BracketLeft, Qt::ShiftModifier),
                 QStringLiteral("speedDown"));
        // 逐帧与 ±1 秒互换键位：句号/逗号是 mpv 与平台原生播放器的逐帧惯例。
        QCOMPARE(registry.actionForKey(Qt::Key_Period, Qt::NoModifier),
                 QStringLiteral("frameStepForward"));
        QCOMPARE(registry.actionForKey(Qt::Key_Comma, Qt::NoModifier),
                 QStringLiteral("frameStepBack"));
        QCOMPARE(registry.actionForKey(Qt::Key_Period, Qt::ShiftModifier),
                 QStringLiteral("seekForward1"));
    }

    void keyTokenCoversNamedAndPunctuationKeys()
    {
        QCOMPARE(ActionRegistry::keyToken(Qt::Key_Z), QStringLiteral("Z"));
        QCOMPARE(ActionRegistry::keyToken(Qt::Key_7), QStringLiteral("7"));
        QCOMPARE(ActionRegistry::keyToken(Qt::Key_F1), QStringLiteral("F1"));
        QCOMPARE(ActionRegistry::keyToken(Qt::Key_F12), QStringLiteral("F12"));
        QCOMPARE(ActionRegistry::keyToken(Qt::Key_Space), QStringLiteral("Space"));
        QCOMPARE(ActionRegistry::keyToken(Qt::Key_Escape), QStringLiteral("Escape"));
        QCOMPARE(ActionRegistry::keyToken(Qt::Key_Tab), QStringLiteral("Tab"));
        QCOMPARE(ActionRegistry::keyToken(Qt::Key_Backspace), QStringLiteral("Backspace"));
        QCOMPARE(ActionRegistry::keyToken(Qt::Key_PageUp), QStringLiteral("PageUp"));
        QCOMPARE(ActionRegistry::keyToken(Qt::Key_PageDown), QStringLiteral("PageDown"));
        QCOMPARE(ActionRegistry::keyToken(Qt::Key_Period), QStringLiteral("."));
        QCOMPARE(ActionRegistry::keyToken(Qt::Key_Comma), QStringLiteral(","));
        QCOMPARE(ActionRegistry::keyToken(Qt::Key_Semicolon), QStringLiteral(";"));
        QCOMPARE(ActionRegistry::keyToken(Qt::Key_Apostrophe), QStringLiteral("'"));
        QCOMPARE(ActionRegistry::keyToken(Qt::Key_Slash), QStringLiteral("/"));
        QCOMPARE(ActionRegistry::keyToken(Qt::Key_Backslash), QStringLiteral("\\"));
        QCOMPARE(ActionRegistry::keyToken(Qt::Key_Equal), QStringLiteral("="));
        QCOMPARE(ActionRegistry::keyToken(Qt::Key_Minus), QStringLiteral("-"));
        QCOMPARE(ActionRegistry::keyToken(Qt::Key_Plus), QStringLiteral("+"));
        QCOMPARE(ActionRegistry::keyToken(Qt::Key_Less), QStringLiteral("<"));
        QCOMPARE(ActionRegistry::keyToken(Qt::Key_Greater), QStringLiteral(">"));
        QVERIFY(ActionRegistry::keyToken(Qt::Key_unknown).isEmpty());
    }

    void parseKeySpecHandlesModifiersAndRejectsGarbage()
    {
        int key = 0;
        int modifiers = 0;
        QVERIFY(ActionRegistry::parseKeySpec(QStringLiteral("Ctrl+O"), &key, &modifiers));
        QCOMPARE(key, static_cast<int>(Qt::Key_O));
        QCOMPARE(modifiers, static_cast<int>(Qt::ControlModifier));

        QVERIFY(ActionRegistry::parseKeySpec(QStringLiteral("Shift+="), &key, &modifiers));
        QCOMPARE(key, static_cast<int>(Qt::Key_Equal));
        QCOMPARE(modifiers, static_cast<int>(Qt::ShiftModifier));

        QVERIFY(ActionRegistry::parseKeySpec(QStringLiteral("F11"), &key, &modifiers));
        QCOMPARE(key, static_cast<int>(Qt::Key_F11));
        QCOMPARE(modifiers, 0);

        QVERIFY(ActionRegistry::parseKeySpec(QStringLiteral("Alt+V"), &key, &modifiers));
        QCOMPARE(key, static_cast<int>(Qt::Key_V));
        QCOMPARE(modifiers, static_cast<int>(Qt::AltModifier));

        QVERIFY(!ActionRegistry::parseKeySpec(QString(), &key, &modifiers));
        QVERIFY(!ActionRegistry::parseKeySpec(QStringLiteral("Hyper+O"), &key, &modifiers));
        QVERIFY(!ActionRegistry::parseKeySpec(QStringLiteral("Ctrl+Nope"), &key, &modifiers));
    }

    void keyTokenAndParseKeySpecRoundTrip()
    {
        // 覆盖 keyToken / parseKeySpec 的全部命名键与标点分支。
        const QVector<int> keys = {
            Qt::Key_A, Qt::Key_Z, Qt::Key_0, Qt::Key_9,
            Qt::Key_F1, Qt::Key_F12, Qt::Key_Space, Qt::Key_Return, Qt::Key_Enter,
            Qt::Key_Escape, Qt::Key_Tab, Qt::Key_Backspace, Qt::Key_Up, Qt::Key_Down,
            Qt::Key_Left, Qt::Key_Right, Qt::Key_Home, Qt::Key_End, Qt::Key_PageUp,
            Qt::Key_PageDown, Qt::Key_Period, Qt::Key_Comma, Qt::Key_Semicolon,
            Qt::Key_Apostrophe, Qt::Key_Slash, Qt::Key_Backslash, Qt::Key_BracketLeft,
            Qt::Key_BracketRight, Qt::Key_Equal, Qt::Key_Minus, Qt::Key_Plus,
            Qt::Key_Less, Qt::Key_Greater,
            // 3.6.0：键盘多媒体键。keyToken 与 parseKeySpec 是两张白名单，
            // 漏一处就是「预设登记了媒体键、按下去毫无反应」，且不会有任何门禁报错。
            Qt::Key_MediaTogglePlayPause, Qt::Key_MediaPlay, Qt::Key_MediaPause,
            Qt::Key_MediaStop, Qt::Key_MediaNext, Qt::Key_MediaPrevious,
            Qt::Key_MediaRecord, Qt::Key_VolumeUp, Qt::Key_VolumeDown, Qt::Key_VolumeMute,
        };
        for (int expected : keys) {
            const QString token = ActionRegistry::keyToken(expected);
            QVERIFY2(!token.isEmpty(), qPrintable(QString::number(expected)));
            int key = 0;
            int modifiers = 99;
            QVERIFY2(ActionRegistry::parseKeySpec(token, &key, &modifiers), qPrintable(token));
            QCOMPARE(key, expected);
            QCOMPARE(modifiers, 0);
        }
    }

    void presetKeysAreParseableAndUnique()
    {
        // 预设表是「整份重写」的输入：里面写了一个认不出的键，应用后那一项就静默变成
        // 「按了没反应」；同一档里两个动作占同一个键，后注册的永远不触发。
        // 两条都只能在表这一层查，运行时不报错。
        QSet<QString> ids;
        for (const ActionRegistry::KeyPreset &preset : ActionRegistry::presetTable()) {
            QVERIFY2(!preset.id.isEmpty(), "preset id 不能为空");
            QVERIFY2(!ids.contains(preset.id), qPrintable(preset.id));
            ids.insert(preset.id);
            QVERIFY2(!preset.zh.isEmpty(), qPrintable(preset.id));
            QVERIFY2(!preset.en.isEmpty(), qPrintable(preset.id));
            QVERIFY2(!preset.note.isEmpty(), qPrintable(preset.id));

            QSet<QString> specs;
            for (const auto &pair : preset.keys) {
                QVERIFY2(pair.first != QString(), qPrintable(preset.id));
                // 空串是「显式解绑」，合法且不参与键位冲突。
                if (pair.second.isEmpty())
                    continue;
                int key = 0;
                int modifiers = 0;
                QVERIFY2(ActionRegistry::parseKeySpec(pair.second, &key, &modifiers),
                         qPrintable(preset.id + QLatin1Char(' ') + pair.first
                                    + QLatin1String(" -> ") + pair.second));
                QVERIFY2(!specs.contains(pair.second),
                         qPrintable(preset.id + QLatin1String(" 内键位重复：") + pair.second));
                specs.insert(pair.second);
            }
        }
        // 六档：出厂 + mpv + VLC + 经典 + 媒体键 + JKL。
        QCOMPARE(ids.size(), 6);
    }

    void newHabitPresetsBindWhatTheyClaim()
    {
        // 两档新预设的存在意义就是「这组键以前绑不上」，所以逐条钉死。
        const auto findPreset = [](const QString &id) -> const ActionRegistry::KeyPreset * {
            for (const ActionRegistry::KeyPreset &preset : ActionRegistry::presetTable()) {
                if (preset.id == id)
                    return &preset;
            }
            return nullptr;
        };
        const ActionRegistry::KeyPreset *media = findPreset(QStringLiteral("media"));
        QVERIFY(media != nullptr);
        QHash<QString, QString> mediaMap;
        for (const auto &pair : media->keys)
            mediaMap.insert(pair.first, pair.second);
        QCOMPARE(mediaMap.value(QStringLiteral("playPause")), QStringLiteral("MediaTogglePlayPause"));
        QCOMPARE(mediaMap.value(QStringLiteral("nextEpisode")), QStringLiteral("MediaNext"));
        QCOMPARE(mediaMap.value(QStringLiteral("prevEpisode")), QStringLiteral("MediaPrevious"));
        QCOMPARE(mediaMap.value(QStringLiteral("stop")), QStringLiteral("MediaStop"));

        const ActionRegistry::KeyPreset *jkl = findPreset(QStringLiteral("jkl"));
        QVERIFY(jkl != nullptr);
        QHash<QString, QString> jklMap;
        for (const auto &pair : jkl->keys)
            jklMap.insert(pair.first, pair.second);
        QCOMPARE(jklMap.value(QStringLiteral("seekBack10")), QStringLiteral("J"));
        QCOMPARE(jklMap.value(QStringLiteral("playPause")), QStringLiteral("K"));
        QCOMPARE(jklMap.value(QStringLiteral("seekForward10")), QStringLiteral("L"));
        // L 在出厂键位里是「循环播放」：不显式解绑，按 L 会变成开始循环而不是快进。
        QVERIFY(jklMap.contains(QStringLiteral("toggleLoop")));
        QVERIFY(jklMap.value(QStringLiteral("toggleLoop")).isEmpty());
    }

    void hasRecognisesRegisteredIds()
    {
        ActionRegistry registry;
        QVERIFY(registry.has(QStringLiteral("playPause")));
        QVERIFY(registry.has(QStringLiteral("exit")));
        QVERIFY(!registry.has(QStringLiteral("nope")));
        QVERIFY(!registry.has(QString()));
    }

    void toneEntryAndBypassShortcut()
    {
        // 音色两个动作是「一套数据两个入口」的那两个入口：菜单入口与旁通键。
        // 键位写成断言，是因为它们和已占用的键（Ctrl+E / E）一旦撞车，
        // 表本身仍然自洽、门禁也不会红，只有按下去没反应。
        ActionRegistry registry;
        QVERIFY(registry.has(QStringLiteral("showToneMenu")));
        QVERIFY(registry.has(QStringLiteral("toggleEqBypass")));

        QVariantMap entry;
        for (const QVariant &item : registry.actions()) {
            const QVariantMap map = item.toMap();
            const QString id = map.value(QStringLiteral("id")).toString();
            if (id == QLatin1String("showToneMenu") || id == QLatin1String("toggleEqBypass")) {
                QCOMPARE(map.value(QStringLiteral("group")).toString(), QStringLiteral("audio"));
                entry.insert(id, map);
            }
        }
        QCOMPARE(entry.size(), 2);
        const QVariantMap toneKeys =
            entry.value(QStringLiteral("showToneMenu")).toMap().value(QStringLiteral("keys")).toMap();
        const QVariantMap bypassKeys =
            entry.value(QStringLiteral("toggleEqBypass")).toMap().value(QStringLiteral("keys")).toMap();
        QCOMPARE(toneKeys.value(QStringLiteral("windows")).toString(), QStringLiteral("Ctrl+E"));
        QCOMPARE(bypassKeys.value(QStringLiteral("windows")).toString(), QStringLiteral("E"));
        // macOS 把 Ctrl 换成 Meta，键位不能两条都留 Ctrl。
        QCOMPARE(toneKeys.value(QStringLiteral("macos")).toString(), QStringLiteral("Meta+E"));
    }

    void dispatchEmitsSignalAndInvokesCallback()
    {
        ActionRegistry registry;
        QSignalSpy spy(&registry, &ActionRegistry::dispatched);
        QVERIFY(registry.dispatch(QStringLiteral("playPause")));
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(0).toString(), QStringLiteral("playPause"));

        QVariant received;
        bool called = false;
        registry.setInvoker([&](const QString &id, const QVariant &value) {
            called = true;
            received = value;
            QCOMPARE(id, QStringLiteral("volumeUp"));
        });
        QVERIFY(registry.dispatch(QStringLiteral("volumeUp"), 12));
        QVERIFY(called);
        QCOMPARE(received.toInt(), 12);
        QCOMPARE(spy.count(), 2);

        QVERIFY(!registry.dispatch(QStringLiteral("nope")));
        QCOMPARE(spy.count(), 2);
    }

    void handleKeyDispatchesRegisteredShortcut()
    {
        ActionRegistry registry;
        QString invoked;
        registry.setInvoker([&](const QString &id, const QVariant &) { invoked = id; });
        QVERIFY(registry.handleKey(Qt::Key_Space, Qt::NoModifier));
        QCOMPARE(invoked, QStringLiteral("playPause"));
        QVERIFY(registry.handleKey(Qt::Key_S, Qt::NoModifier));
        QCOMPARE(invoked, QStringLiteral("stop"));
        QVERIFY(!registry.handleKey(Qt::Key_Return, Qt::NoModifier));
        QCOMPARE(invoked, QStringLiteral("stop"));
    }

    // 轨道切换必须有用户可见反馈，且从陈旧 selected 里也能算出正确的下一条。
    void trackCyclerNotices()
    {
        using namespace trackcycle;

        const auto noAudio = cycleAudio({});
        QVERIFY(!noAudio.changed);
        QVERIFY(noAudio.notice.contains(QStringLiteral("没有音轨")));
        QVERIFY(cycleSubtitle({}).notice.contains(QStringLiteral("没有字幕轨")));
        QVERIFY(toggleSubtitle({}).notice.contains(QStringLiteral("没有字幕轨")));

        // 单音轨：不切换，但必须告诉用户只有一条。
        const auto single = cycleAudio({makeTrack(QStringLiteral("audio"), 1, true,
                                                  QStringLiteral("日语"),
                                                  QStringLiteral("jpn"))});
        QVERIFY(!single.changed);
        QVERIFY(single.notice.contains(QStringLiteral("仅 1")));
        QVERIFY(single.notice.contains(QStringLiteral("日语")));

        // 双音轨：第 1 条 → 第 2 条，提示含序号与描述。
        const auto nextAudio = cycleAudio({makeTrack(QStringLiteral("audio"), 1, true,
                                                     QStringLiteral("日语")),
                                           makeTrack(QStringLiteral("audio"), 2, false,
                                                     QStringLiteral("英语"))});
        QVERIFY(nextAudio.changed);
        QCOMPARE(nextAudio.trackId, 2);
        QVERIFY(nextAudio.notice.contains(QStringLiteral("2/2")));
        QVERIFY(nextAudio.notice.contains(QStringLiteral("英语")));

        // 字幕：未选中时选第一条；选中最后一条时循环到关闭。
        const auto firstSub = cycleSubtitle({makeTrack(QStringLiteral("sub"), 3, false),
                                             makeTrack(QStringLiteral("sub"), 4, false)});
        QVERIFY(firstSub.changed);
        QCOMPARE(firstSub.trackId, 3);
        QVERIFY(firstSub.notice.contains(QStringLiteral("1/2")));

        const auto closed = cycleSubtitle({makeTrack(QStringLiteral("sub"), 3, false),
                                           makeTrack(QStringLiteral("sub"), 4, true)});
        QVERIFY(closed.changed);
        QCOMPARE(closed.trackId, -1);
        QVERIFY(closed.notice.contains(QStringLiteral("关闭")));

        // 没有标题/语言/编码时，描述要有兜底：说清是内嵌字幕并带上轨道号，不能是空串。
        const auto bare = toggleSubtitle({makeTrack(QStringLiteral("sub"), 7, false)});
        QVERIFY(bare.changed);
        QCOMPARE(bare.trackId, 7);
        QVERIFY(bare.notice.contains(QStringLiteral("内嵌字幕")));
        QVERIFY(bare.notice.contains(QStringLiteral("第 7 条")));
    }

    // 双字幕：第二字幕必须避开主字幕那条，且从「关」开始循环、到最后回到「关」。
    void secondarySubtitleCycler()
    {
        using namespace trackcycle;

        const QVariantList dual = {makeTrack(QStringLiteral("sub"), 1, true, QStringLiteral("中文")),
                                   makeTrack(QStringLiteral("sub"), 2, false, QStringLiteral("英语"))};

        // 主字幕是 1，第二字幕候选只有 2：关 → 2 → 关。
        const auto first = cycleSecondarySubtitle(dual, -1, 1);
        QVERIFY(first.changed);
        QCOMPARE(first.trackId, 2);
        QVERIFY(first.notice.contains(QStringLiteral("第二字幕")));
        QVERIFY(first.notice.contains(QStringLiteral("1/1")));

        const auto wrapped = cycleSecondarySubtitle(dual, 2, 1);
        QVERIFY(wrapped.changed);
        QCOMPARE(wrapped.trackId, -1);
        QVERIFY(wrapped.notice.contains(QStringLiteral("关闭")));

        // 只有一条字幕：它已经在主字幕位置，第二字幕没有候选。
        const auto single = cycleSecondarySubtitle({makeTrack(QStringLiteral("sub"), 5, true)}, -1, 5);
        QVERIFY(!single.changed);
        QVERIFY(single.notice.contains(QStringLiteral("只有一条字幕")));

        // toggle：关着就开（仍避开主字幕），开着就关。
        const auto opened = toggleSecondarySubtitle(dual, -1, 1);
        QVERIFY(opened.changed);
        QCOMPARE(opened.trackId, 2);
        const auto closedAgain = toggleSecondarySubtitle(dual, 2, 1);
        QVERIFY(closedAgain.changed);
        QCOMPARE(closedAgain.trackId, -1);

        // 主字幕没选中时，第一条就是候选。
        const auto noPrimary = toggleSecondarySubtitle(dual, -1, -1);
        QCOMPARE(noPrimary.trackId, 1);
    }

    // 轨道行不能只有「轨道 1 subrip」这种内部口径，要给人读得懂的名字。
    void trackLabelsAreReadable()
    {
        using namespace trackcycle;

        QCOMPARE(languageName(QStringLiteral("zh")), QStringLiteral("中文"));
        QCOMPARE(languageName(QStringLiteral("ZH-CN")), QStringLiteral("简体中文"));
        QCOMPARE(languageName(QStringLiteral("eng")), QStringLiteral("英语"));
        QCOMPARE(languageName(QStringLiteral("und")), QStringLiteral("UND"));
        QVERIFY(languageName(QString()).isEmpty());
        QCOMPARE(codecName(QStringLiteral("subrip")), QStringLiteral("SRT"));
        QCOMPARE(codecName(QStringLiteral("hdmv_pgs_subtitle")), QStringLiteral("PGS"));
        QVERIFY(codecName(QString()).isEmpty());

        // 有标题：标题优先，语言与编码作补充。
        QCOMPARE(labelFor(makeTrack(QStringLiteral("sub"), 1, true, QStringLiteral("导演评论"),
                                    QStringLiteral("zh"), QStringLiteral("ass"))),
                 QStringLiteral("导演评论 · 中文 · ASS"));

        // 外挂字幕没元数据：用文件名（去掉目录与扩展名）当主名。
        QVariantMap external = makeTrack(QStringLiteral("sub"), 2, false);
        external.insert(QStringLiteral("external"), true);
        external.insert(QStringLiteral("externalFile"),
                        QStringLiteral("D:/Media/Movies/Interstellar.zh.ass"));
        QCOMPARE(labelFor(external), QStringLiteral("Interstellar.zh"));

        // 强制标记要显式说出来，否则用户看不出这条字幕为什么只翻外语。
        QVariantMap forced = makeTrack(QStringLiteral("sub"), 3, false, QString(), QStringLiteral("en"));
        forced.insert(QStringLiteral("forced"), true);
        QVERIFY(labelFor(forced).endsWith(QStringLiteral("强制")));
    }
};

QTEST_GUILESS_MAIN(TestActions)
#include "tst_actions.moc"
