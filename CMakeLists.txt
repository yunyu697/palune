cmake_minimum_required(VERSION 3.21)

# 版本号唯一来源：仓库根目录 VERSION 文件。
# 规则：预发布必须带序号（1.0.0-alphaN / -betaN / -RCn，裸后缀不合法）；
# minor / patch <= 10，alpha/beta 编号 <= 99，RC 序号不设上限。
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" PALUNE_VERSION LIMIT_COUNT 1)
string(STRIP "${PALUNE_VERSION}" PALUNE_VERSION)

# VERSION 变更必须触发重新配置：否则增量构建会继续用旧的 PALUNE_VERSION 编出
# 「VERSION 写 1.2.0、exe --version 仍回 1.1.1」的包，发版前核对版本时会被骗过。
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")

# 数值段也一律从 VERSION 解析（预发布后缀截断）。此前写死 1/0/0，发 1.2.0 时仍是 1.0.0，
# 与「版本号单源」的规则相悖。
string(REGEX MATCH "^([0-9]+)\\.([0-9]+)\\.([0-9]+)" _palune_version_match "${PALUNE_VERSION}")
set(PALUNE_VERSION_NUMERIC_MAJOR ${CMAKE_MATCH_1})
set(PALUNE_VERSION_NUMERIC_MINOR ${CMAKE_MATCH_2})
set(PALUNE_VERSION_NUMERIC_PATCH ${CMAKE_MATCH_3})

project(Palune VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Widgets Quick QuickControls2 Network OpenGL Test
    OPTIONAL_COMPONENTS DBus)
qt_standard_project_setup()

# 能力声明源 → C++ 表（唯一声明源是 specs/capabilities.tsv）
#
# 为什么生成而不是手写：动作、键位、分区三样东西此前各写一份（cpp 表 / 设置页 / 控制条），
# 加一条动作要改三处、漏一处就静默不生效。生成之后「新增一个动作」= 在 TSV 里加一行。
# DEPENDS 指向 TSV 本身，改表即重生成（不依赖 configure 期缓存，避免 VERSION 那类旧号问题）。
set(PALUNE_GENERATED_DIR "${CMAKE_BINARY_DIR}/generated")
set(PALUNE_ACTION_INC "${PALUNE_GENERATED_DIR}/ActionTable.inc")
find_package(Python3 COMPONENTS Interpreter REQUIRED)
add_custom_command(
    OUTPUT "${PALUNE_ACTION_INC}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen/gen_capabilities.py"
            --out "${PALUNE_ACTION_INC}"
            --tsv "${CMAKE_CURRENT_SOURCE_DIR}/specs/capabilities.tsv"
    DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/specs/capabilities.tsv"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen/gen_capabilities.py"
    COMMENT "生成 ActionTable.inc（来自 specs/capabilities.tsv）"
    VERBATIM)
# 圆角阶梯 → C++ 常量（唯一真值是 qml/tokens/Tokens.qml）
#
# 为什么生成：窗口圆角真身在 Tokens.qml，C++ 侧原本写字面量 8/18/12 再靠注释对齐。
# D8 只能判「值在阶梯内」，判不出「C++ 用的是哪一档」——把 A 从 radiusM 换成 radiusS，
# D8 依然绿，而外框圆角与内部卡片就不再同心。生成后 C++ 只能写 RadiusTokens::m 这类具名常量。
set(PALUNE_RADIUS_INC "${PALUNE_GENERATED_DIR}/RadiusTokens.inc")
add_custom_command(
    OUTPUT "${PALUNE_RADIUS_INC}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen/gen_radius_tokens.py"
            --out "${PALUNE_RADIUS_INC}"
            --tokens "${CMAKE_CURRENT_SOURCE_DIR}/qml/tokens/Tokens.qml"
    DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/qml/tokens/Tokens.qml"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen/gen_radius_tokens.py"
    COMMENT "生成 RadiusTokens.inc（来自 qml/tokens/Tokens.qml）"
    VERBATIM)
# mpv 纯镜像标量属性 → Q_PROPERTY / getter / setter / 观察分支
#
# 为什么生成：这类属性「声明、访问器、观察注册、switch 分支、成员缓存」五处必须同步，
# 手写时漏一处就是静默不生效（值写不进、或写进了界面不动）。带业务副作用的属性
# （duration 判直播、track-list 刷轨表等）不能由生成器表达，它们在 TSV 里标 manual。
set(PALUNE_MPV_INC "${PALUNE_GENERATED_DIR}/MpvProps.inc")
add_custom_command(
    OUTPUT "${PALUNE_MPV_INC}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen/gen_mpv_props.py"
            --out "${PALUNE_MPV_INC}"
            --tsv "${CMAKE_CURRENT_SOURCE_DIR}/specs/mpv-props.tsv"
    DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/specs/mpv-props.tsv"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen/gen_mpv_props.py"
    COMMENT "生成 MpvProps.inc（来自 specs/mpv-props.tsv）"
    VERBATIM)
# 设置页设置行 → 搜索/命令面板索引（唯一声明源仍是 qml/SettingsPanel.qml 的 SettingRow）。
# 4.9.0 T-122：设置页按页懒加载后不再实例化全部页面递归收集，改由构建期从同一份 QML 抽取。
set(PALUNE_SETTINGS_INDEX_INC "${PALUNE_GENERATED_DIR}/SettingsSearchIndex.inc")
set(PALUNE_SETTINGS_PAGE_FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/qml/settings/SettingsPageGeneral.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/qml/settings/SettingsPageAssociations.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/qml/settings/SettingsPagePlayback.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/qml/settings/SettingsPageMouse.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/qml/settings/SettingsPageSubtitle.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/qml/settings/SettingsPageAudio.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/qml/settings/SettingsPageShortcuts.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/qml/settings/SettingsPageLibrary.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/qml/settings/SettingsPageStorage.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/qml/settings/SettingsPageAbout.qml")
add_custom_command(
    OUTPUT "${PALUNE_SETTINGS_INDEX_INC}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen/gen_settings_index.py"
            --pages-dir "${CMAKE_CURRENT_SOURCE_DIR}/qml/settings"
            --out "${PALUNE_SETTINGS_INDEX_INC}"
    DEPENDS
        ${PALUNE_SETTINGS_PAGE_FILES}
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen/gen_settings_index.py"
    COMMENT "生成 SettingsSearchIndex.inc（来自 qml/settings 的 SettingRow）"
    VERBATIM)
add_custom_target(palune_generated DEPENDS "${PALUNE_ACTION_INC}" "${PALUNE_RADIUS_INC}"
                                         "${PALUNE_MPV_INC}" "${PALUNE_SETTINGS_INDEX_INC}")

add_library(palune_core STATIC
    src/core/AppPaths.cpp
    src/core/AppPaths.h
    src/core/CredentialStore.cpp
    src/core/CredentialStore.h
    src/core/ProcessMetrics.cpp
    src/core/ProcessMetrics.h
    src/core/StartupClock.cpp
    src/core/StartupClock.h
    src/app/SingleInstance.cpp
    src/app/SingleInstance.h
    src/app/FileAssociations.cpp
    src/app/FileAssociations.h
    src/media/MediaSuffixes.h
    src/window/DropPaths.cpp
    src/window/DropPaths.h
    src/subtitle/SubtitleSearch.cpp
    src/subtitle/SubtitleSearch.h
    src/subtitle/SubtitleFinder.cpp
    src/subtitle/SubtitleFinder.h
    src/subtitle/SubtitleMemory.cpp
    src/subtitle/SubtitleMemory.h
    src/media/WatchHistory.cpp
    src/media/WatchHistory.h
    src/media/Bookmarks.cpp
    src/media/Bookmarks.h
    src/mpv/MpvClient.cpp
    src/mpv/MpvClient.h
    src/mpv/AbClipExporter.cpp
    src/mpv/AbClipExporter.h
    src/mpv/SeekThumbService.cpp
    src/mpv/SeekThumbService.h
    src/player/PlayerState.cpp
    src/player/PlayerState.h
    src/settings/Settings.cpp
    src/settings/Settings.h
    src/settings/Preferences.cpp
    src/settings/Preferences.h
    src/settings/Toml.cpp
    src/settings/Toml.h
    src/theme/LayoutHost.cpp
    src/theme/LayoutHost.h
    src/theme/ThemeRegistry.cpp
    src/theme/ThemeRegistry.h
    src/ui/UiStateStore.cpp
    src/ui/UiStateStore.h
    src/ui/CompactController.cpp
    src/ui/CompactController.h
    src/ui/ActionRegistry.cpp
    src/ui/ActionRegistry.h
    src/ui/TrackCycler.cpp
    src/ui/TrackCycler.h
    src/ui/PlayQueue.cpp
    src/ui/PlayQueue.h
    src/ui/QueueFolderWatcher.cpp
    src/ui/QueueFolderWatcher.h
    src/media/MediaLibraryService.cpp
    src/media/MediaLibraryService.h
    src/media/ThumbnailProvider.cpp
    src/media/ThumbnailProvider.h
    src/media/MediaServerAdapter.h
    src/media/MediaServerHttp.cpp
    src/media/MediaServerHttp.h
    src/media/JellyfinAdapter.cpp
    src/media/JellyfinAdapter.h
    src/media/PlexAdapter.cpp
    src/media/PlexAdapter.h
    src/media/Types.h
    src/update/UpdateManifest.cpp
    src/update/UpdateManifest.h
    src/update/UpdateCrypto.cpp
    src/update/UpdateCrypto.h
    src/update/UpdateService.cpp
    src/update/UpdateService.h
    src/update/Version.cpp
    src/update/Version.h
    src/diag/CrashBreadcrumb.cpp
    src/diag/CrashBreadcrumb.h
    src/diag/Log.cpp
    src/diag/Log.h
    src/system/SystemMediaControls.cpp
    src/system/SystemMediaControls.h
    src/system/SystemMediaControls_p.h
)
target_include_directories(palune_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_BINARY_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/libmpv/include
)
# 生成物必须先于编译存在（include 的是构建目录里的文件，不是源文件）。
add_dependencies(palune_core palune_generated)
target_link_libraries(palune_core PUBLIC
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Quick Qt6::QuickControls2 Qt6::Network Qt6::OpenGL
)
target_compile_definitions(palune_core PUBLIC
    PALUNE_VERSION="${PALUNE_VERSION}"
    PALUNE_VERSION_NUMERIC_MAJOR=${PALUNE_VERSION_NUMERIC_MAJOR}
    PALUNE_VERSION_NUMERIC_MINOR=${PALUNE_VERSION_NUMERIC_MINOR}
    PALUNE_VERSION_NUMERIC_PATCH=${PALUNE_VERSION_NUMERIC_PATCH}
    # 回归测试用它定位 qa/runtime/samples 下的真实样本。
    PALUNE_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
)
if(WIN32)
    # Qt 6 的 QRhi 公开头在版本目录下；Qt6::Gui 的 include 路径只到 include/QtGui 与 include，
    # 直接 <rhi/qrhi.h> 找不到，这里补版本目录（MpvD3D11Item 用 QRhi 包原生 D3D11 纹理）。
    target_include_directories(palune_core PRIVATE
        "${Qt6_DIR}/../../../include/QtGui/${Qt6_VERSION}/QtGui")
    # ole32：ThumbnailProvider 用 IShellItemImageFactory（SHCreateItemFromParsingName）。
    # advapi32：CredentialStore 用 CredWriteW / CredReadW / CredDeleteW。
    # WindowsApp：SystemMediaControls 用 C++/WinRT（RoGetActivationFactory、
    # ISystemMediaTransportControlsInterop、GlobalSystemMediaTransportControlsSessionManager）。
    target_link_libraries(palune_core PUBLIC user32 dwmapi shell32 psapi ole32 advapi32 WindowsApp d3d11 dxgi)
endif()

# 系统媒体控制：三平台各一份后端 TU（facade 在 SystemMediaControls.cpp）。
#   Windows  SMTC（C++/WinRT）
#   macOS    Now Playing（MPNowPlayingInfoCenter + MPRemoteCommandCenter，Objective-C++）
#   Linux    MPRIS2（QtDBus 服务）
if(WIN32)
    target_sources(palune_core PRIVATE src/system/SystemMediaControls_win.cpp)
elseif(APPLE)
    enable_language(OBJCXX)
    target_sources(palune_core PRIVATE src/system/SystemMediaControls_mac.mm)
    # MediaPlayer：MPNowPlayingInfoCenter / MPRemoteCommandCenter。
    # Foundation：NSMutableDictionary/NSArray（Now Playing 的 info 字典）。
    target_link_libraries(palune_core PUBLIC "-framework MediaPlayer" "-framework Foundation")
elseif(UNIX)
    target_sources(palune_core PRIVATE src/system/SystemMediaControls_linux.cpp)
    # QtDBus 随 qtbase 一起发布；缺失时该 TU 退化成「本平台无实现」，构建不失败。
    if(TARGET Qt6::DBus)
        target_link_libraries(palune_core PUBLIC Qt6::DBus)
        target_compile_definitions(palune_core PUBLIC PALUNE_HAVE_QTDBUS=1)
    else()
        message(WARNING "找不到 Qt6::DBus：Linux 的 MPRIS 系统媒体控制不可用（设置里该行不显示）")
    endif()
endif()

# MSVC 运行时 vcruntime140 / msvcp140 必须与 exe 同目录，否则干净机器双击 0xC0000135。
# windeployqt 的 --compiler-runtime 只部署 vc_redist.x64.exe（还要再跑一次安装器），
# 这里直接从 VC Redist 目录取 CRT DLL，确定性更高；构建树与安装树共用这一份清单。
set(PALUNE_MSVC_CRT_DLLS "")
if(MSVC AND WIN32)
    set(_palune_vc_root "")
    if(DEFINED ENV{VCINSTALLDIR} AND EXISTS "$ENV{VCINSTALLDIR}/Redist")
        set(_palune_vc_root "$ENV{VCINSTALLDIR}")
    endif()
    if(NOT _palune_vc_root AND CMAKE_CXX_COMPILER)
        set(_palune_probe "${CMAKE_CXX_COMPILER}")
        foreach(_i RANGE 7)
            get_filename_component(_palune_probe "${_palune_probe}" DIRECTORY)
            if(EXISTS "${_palune_probe}/Redist")
                set(_palune_vc_root "${_palune_probe}")
                break()
            endif()
        endforeach()
    endif()
    if(_palune_vc_root)
        file(GLOB _palune_crt
            "${_palune_vc_root}/Redist/MSVC/*/x64/Microsoft.VC*.CRT/*.dll")
        list(SORT _palune_crt)
        foreach(_name IN ITEMS vcruntime140.dll vcruntime140_1.dll msvcp140.dll
                               msvcp140_1.dll msvcp140_2.dll concrt140.dll)
            foreach(_file IN LISTS _palune_crt)
                get_filename_component(_base "${_file}" NAME)
                if(_base STREQUAL _name)
                    list(APPEND PALUNE_MSVC_CRT_DLLS "${_file}")
                endif()
            endforeach()
        endforeach()
    endif()
    if(PALUNE_MSVC_CRT_DLLS)
        message(STATUS "MSVC 运行时随构建树/安装包部署：${_palune_vc_root}")
    else()
        message(WARNING "未找到 MSVC 运行时（VCINSTALLDIR / 编译器路径），"
                        "构建树里的 exe 在没装 VC Redist 的机器上会缺 vcruntime140.dll")
    endif()
endif()

qt_add_executable(Palune
    src/app/main.cpp
    src/app/AppController.cpp
    src/app/AppController.h
    src/app/ShotContexts.cpp
    src/app/ShotContexts.h
    src/window/VideoWindow.cpp
    src/window/VideoWindow.h
    src/window/MpvRenderItem.cpp
    src/window/MpvRenderItem.h
    src/window/MpvD3D11Item.cpp
    src/window/MpvD3D11Item.h
    src/window/OverlayWindow.cpp
    src/window/OverlayWindow.h
    src/window/PipSnap.h
    src/window/TaskbarThumbs.cpp
    src/window/TaskbarThumbs.h
    src/window/WindowController.cpp
    src/window/WindowController.h
    src/window/SettingsWindow.cpp
    src/window/SettingsWindow.h
    src/m0/SelfTest.cpp
    src/m0/SelfTest.h
)

if(WIN32)
    # Qt 6 的 QRhi 公开头在版本目录下；Qt6::Gui 的 include 路径只到 include/QtGui 与 include，
    # 直接 <rhi/qrhi.h> 找不到，这里补版本目录（MpvD3D11Item 用 QRhi 包原生 D3D11 纹理）。
    target_include_directories(Palune PRIVATE
        "${Qt6_DIR}/../../../include/QtGui/${Qt6_VERSION}/QtGui")
endif()

qt_add_resources(Palune "app_resources"
    PREFIX "/"
    FILES
        qml/Main.qml
        qml/SettingsPanel.qml
        qml/SettingsWindow.qml
        qml/settings/SettingsPageGeneral.qml
        qml/settings/SettingsPageAssociations.qml
        qml/settings/SettingsPagePlayback.qml
        qml/settings/SettingsPageMouse.qml
        qml/settings/SettingsPageSubtitle.qml
        qml/settings/SettingsPageAudio.qml
        qml/settings/SettingsPageShortcuts.qml
        qml/settings/SettingsPageLibrary.qml
        qml/settings/SettingsPageStorage.qml
        qml/settings/SettingsPageAbout.qml
        qml/UpdateSection.qml
        qml/LibraryPanel.qml
        qml/QueuePanel.qml
        qml/TrackMenu.qml
        qml/SubtitleSearch.qml
        qml/CommandPalette.qml
        qml/tokens/qmldir
        qml/tokens/Tokens.qml
        qml/components/PillButton.qml
    qml/components/StatusChips.qml
        qml/components/LinkButton.qml
        qml/components/NameText.js
    qml/components/Dock.js
    qml/components/LayoutMetrics.js
    qml/components/ListColumns.js
    qml/components/PosterGrid.js
    qml/components/TimeText.js
        qml/components/ChannelLayouts.js
        qml/components/WheelAction.js
        qml/components/SeekScrub.js
        qml/components/WindowDrag.js
        qml/components/QueueDock.js
        qml/components/ShowModel.js
        qml/components/IconButton.qml
            qml/components/TintedIcon.qml
        qml/components/SpeedMenu.qml
        qml/components/AspectPopup.qml
        qml/components/SeekBar.qml
        qml/components/VolumeBar.qml
        qml/components/TransportCapacity.qml
        qml/components/TransportOverflow.qml
        qml/components/TransportOverflowRow.qml
        qml/components/ViewModeToggle.qml
        qml/components/SeasonMenu.qml
        qml/components/MetaFilterMenu.qml
        qml/components/EmptyState.qml
        qml/components/WindowButtons.qml
        qml/components/FocusRing.qml
        qml/components/ContextMenu.qml
        qml/components/PanelInputShield.qml
        qml/components/AdjustOsd.qml
        qml/components/SettingRow.qml
    qml/components/SettingGroupHead.qml
        qml/components/SettingSlider.qml
        qml/components/ChromeSheen.qml
        qml/components/SettingSwitch.qml
        qml/components/SettingSegments.qml
        qml/components/SettingSelect.qml
        qml/components/SettingStepper.qml
        qml/components/StackBar.qml
        qml/components/RangeRail.qml
        qml/components/ChannelField.qml
        qml/components/DynamicsPreview.qml
        qml/components/BypassChain.qml
        qml/components/OutlinedText.qml
        qml/shell/VideoHost.qml
        qml/layouts/LayoutA/LayoutA.qml
        qml/layouts/LayoutC/LayoutC.qml
        qml/library/MediaLibraryEmpty.qml
        resources/trust/update.pub
        resources/trust/test-update.pub
        resources/icons/aspect.svg
        resources/icons/audio-track.svg
        resources/icons/chapters.svg
        resources/icons/chevron-down.svg
        resources/icons/chevron-up.svg
        resources/icons/close.svg
        resources/icons/folder.svg
        resources/icons/fullscreen-exit.svg
        resources/icons/fullscreen.svg
        resources/icons/library.svg
        resources/icons/load.svg
        resources/icons/media.svg
        resources/icons/more.svg
        resources/icons/next-episode.svg
        resources/icons/pause.svg
        resources/icons/pin.svg
        resources/icons/play.svg
        resources/icons/plus.svg
        resources/icons/prev-episode.svg
        resources/icons/queue.svg
        resources/icons/recent.svg
        resources/icons/repeat.svg
        resources/icons/save.svg
        resources/icons/seek-back.svg
        resources/icons/seek-forward.svg
        resources/icons/settings.svg
        resources/icons/skip-intro.svg
        resources/icons/sort.svg
        resources/icons/speed.svg
        resources/icons/subtitle.svg
        resources/icons/sync.svg
        resources/icons/trash.svg
        resources/icons/volume-mute.svg
        resources/icons/volume.svg
        i18n/palune_en_US.qm
        packaging/palune-256.png
        resources/brand/png/palune-16.png
        resources/brand/png/palune-24.png
        resources/brand/png/palune-32.png
        resources/brand/png/palune-48.png
        resources/brand/png/palune-64.png
        resources/brand/png/palune-128.png
        resources/brand/png/palune-256.png
        resources/brand/png/palune-512.png
        resources/brand/png/palune-1024.png
        resources/brand/png/tray-template-18.png
        resources/brand/png/tray-template-36.png
)

# QML/资源内容变更必须重跑 rcc（4.9.0 T-82 实测踩坑）。
# VS 生成器不把单个 .qml 的内容变更当成 rcc 的依赖：改完菜单只 --build 会报
# 「已是最新」，exe 里仍是上一版界面（旧界面差点被打进安装包）。
# 这里在每次构建前比一次时间戳：源头比产物新就删掉过期的 qrc_app_resources.cpp，
# 产物缺失 → rcc 必然重跑。绝不能反过来 touch 产物，那等于把旧内容标成最新。
add_custom_target(app_resources_fresh
    COMMAND ${CMAKE_COMMAND}
        -DAPP_RES_OUT=${CMAKE_CURRENT_BINARY_DIR}/.qt/rcc/qrc_app_resources.cpp
        -DAPP_RES_QML_DIR=${CMAKE_CURRENT_SOURCE_DIR}/qml
        -DAPP_RES_ASSET_DIR=${CMAKE_CURRENT_SOURCE_DIR}/resources
        -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/fresh_app_resources.cmake
    COMMENT "检查 QML/资源是否需要重跑 rcc"
    VERBATIM)
add_dependencies(Palune app_resources_fresh palune_generated)

if(WIN32)
    set_target_properties(Palune PROPERTIES WIN32_EXECUTABLE TRUE)
    # 资源里的图标给 exe 用（任务栏/资源管理器），否则 Windows 显示默认空白图标。
    target_sources(Palune PRIVATE packaging/palune.rc)
elseif(APPLE)
    # 品牌图标：与 Windows 同一份 SVG 源导出的 .icns，装进 .app/Contents/Resources。
    set_source_files_properties(resources/brand/palune.icns PROPERTIES
        MACOSX_PACKAGE_LOCATION "Resources")
    target_sources(Palune PRIVATE resources/brand/palune.icns)
    # 必须是 bundle，macdeployqt 才会部署 Qt 运行时（否则会跳过运行时部署）。
    # 自定义 Info.plist：冻结 bundle id 与 palune:// 协议注册（M1 判据 13）。
    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/packaging/macos/Info.plist.in"
        "${CMAKE_CURRENT_BINARY_DIR}/Info.plist"
        @ONLY
    )
    set_target_properties(Palune PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_BINARY_DIR}/Info.plist"
        MACOSX_BUNDLE_BUNDLE_NAME "Palune"
        MACOSX_BUNDLE_ICON_FILE "palune.icns"
        MACOSX_BUNDLE_GUI_IDENTIFIER "app.palune.player"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PALUNE_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "1.0.0"
    )
endif()

target_link_libraries(Palune PRIVATE palune_core)

# 把 libmpv / libsodium 复制到可执行文件旁（运行时动态加载，文件名随平台不同）。
# 缺文件时跳过；CI 的常规构建没有本地二进制也能通过编译。
set(PALUNE_RUNTIME_LIBS "")
foreach(_rel IN ITEMS
        "third_party/libmpv/libmpv-2.dll"
        "third_party/libmpv/libmpv.dylib"
        "third_party/libmpv/libmpv.2.dylib"
        "third_party/libmpv/libmpv.so.2"
        "third_party/libsodium/libsodium.dll"
        "third_party/libsodium/libsodium.dylib"
        "third_party/libsodium/libsodium.so.23")
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${_rel}")
        list(APPEND PALUNE_RUNTIME_LIBS "${CMAKE_CURRENT_SOURCE_DIR}/${_rel}")
    endif()
endforeach()

# 所有可执行 target 一律 POST_BUILD 部署运行时依赖。
# 理由：构建树里的 exe 和安装树一样会被直接双击（实机已出现 tst_*.exe 双击弹
# 「系统错误：找不到 Qt6Test.dll / Qt6Gui.dll」，弹框由 csrss 持有、正文读不到），
# 只给 Palune 做 windeployqt 堵不住这个入口。
# 具体步骤放在 cmake/deploy_qt_runtime.cmake 里，用 file(LOCK) 串行化：
# 所有 exe 输出到同一目录，并行 POST_BUILD 同时跑 windeployqt 会在 Windows 上
# 抢写同一批 DLL。
function(palune_deploy_dependencies target)
    if(NOT WIN32)
        return()
    endif()
    set(_extra "")
    if(target STREQUAL "Palune")
        list(APPEND _extra "-DQML_SRC_DIR=${CMAKE_CURRENT_SOURCE_DIR}/qml")
    endif()
    if(target MATCHES "^tst_")
        list(APPEND _extra "-DTEST_LIB=$<TARGET_FILE_DIR:Qt6::Core>/Qt6Test.dll")
    endif()
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND}
            "-DEXE=$<TARGET_FILE:${target}>"
            "-DDEST=$<TARGET_FILE_DIR:${target}>"
            "-DWINDEPLOYQT=${WINDEPLOYQT_EXECUTABLE}"
            "-DQT_CONF=${CMAKE_CURRENT_SOURCE_DIR}/packaging/qt.conf"
            "-DCRT=${PALUNE_MSVC_CRT_DLLS}"
            "-DRUNTIME_LIBS=${PALUNE_RUNTIME_LIBS}"
            "-DLOCK=${CMAKE_BINARY_DIR}/palune-deploy.lock"
            ${_extra}
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/deploy_qt_runtime.cmake"
        COMMENT "部署运行时依赖（${target}）：Qt DLL / platforms 插件 / CRT / qt.conf"
        VERBATIM)
endfunction()

palune_deploy_dependencies(Palune)

# 文件关联图标随程序分发；ProgID 的 DefaultIcon 指向 <exe目录>/icons/<ext>.ico。
# 只拷 formats 子目录，让图标直接落在 icons/<ext>.ico（与 iconPathFor 查找路径一致）。
add_custom_command(TARGET Palune POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/formats"
            "$<TARGET_FILE_DIR:Palune>/icons"
    COMMENT "部署文件关联图标")

# ---------------------------------------------------------------------------
# 安装与打包（release 工作流使用：Windows NSIS/MSI、macOS dmg、Linux AppImage/deb/rpm）
# ---------------------------------------------------------------------------
include(GNUInstallDirs)

install(TARGETS Palune
    BUNDLE  DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
install(FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/README.md"
    "${CMAKE_CURRENT_SOURCE_DIR}/NOTICE.md"
    "${CMAKE_CURRENT_SOURCE_DIR}/VERSION"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/palune"
)
# 许可说明里承诺「安装目录下的 NOTICE.md」，所以 bin 旁也放一份。
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/NOTICE.md" DESTINATION "${CMAKE_INSTALL_BINDIR}")
# qt.conf 与 exe 同目录：把 Qt 的插件/QML/翻译路径钉死在安装目录，不再受外部 Qt 前缀影响。
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/packaging/qt.conf" DESTINATION "${CMAKE_INSTALL_BINDIR}")

# MSVC 运行时随包安装（清单在文件开头统一探测，构建树与安装树共用同一份）。
if(PALUNE_MSVC_CRT_DLLS)
    install(FILES ${PALUNE_MSVC_CRT_DLLS} DESTINATION "${CMAKE_INSTALL_BINDIR}")
endif()

# libmpv / libsodium 是运行时 dlopen 加载的动态库，安装器不会自动带上，必须显式安装。
if(APPLE)
    set(PALUNE_RUNTIME_DIR "Palune.app/Contents/MacOS")
else()
    set(PALUNE_RUNTIME_DIR "${CMAKE_INSTALL_BINDIR}")
endif()
foreach(_lib
        "third_party/libmpv/libmpv-2.dll"
        "third_party/libmpv/libmpv.dylib"
        "third_party/libmpv/libmpv.2.dylib"
        "third_party/libmpv/libmpv.so.2"
        "third_party/libsodium/libsodium.dll"
        "third_party/libsodium/libsodium.dylib"
        "third_party/libsodium/libsodium.so.23")
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${_lib}")
        install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/${_lib}" DESTINATION "${PALUNE_RUNTIME_DIR}")
    endif()
endforeach()

# 文件关联图标：安装到 <运行目录>/icons/<ext>.ico，与 built 树的路径保持一致，
# 供 ProgID 的 DefaultIcon 直接引用。
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/formats/"
        DESTINATION "${PALUNE_RUNTIME_DIR}/icons")

# 把 Qt 运行时依赖部署进安装树。
# Windows 不用 qt_generate_deploy_app_script：它生成的脚本对含空格路径（"Program Files"、
# 用户名带空格）不加引号，cpack 的 install 阶段会直接失败；统一改用下面的 windeployqt。
# 非 Windows 仍走官方脚本（macOS 的 macdeployqt 由它调用）。
if(NOT WIN32)
    # Qt 6.9 的 macdeployqt 已移除 --compiler-runtime 参数，显式传入会直接报
    # "Unknown argument"；编译器运行库由系统提供，不需要也不应再传。
    qt_generate_deploy_app_script(TARGET Palune OUTPUT_SCRIPT PALUNE_DEPLOY_SCRIPT
        NO_UNSUPPORTED_PLATFORM_ERROR)
    install(SCRIPT ${PALUNE_DEPLOY_SCRIPT})
endif()

# Windows：windeployqt 一次补齐 Qt DLL、platforms 插件与 QML 模块。
# MSVC 运行时由上面的 install(FILES) 直接部署；这里用 --no-compiler-runtime 避免
# 把 vc_redist.x64.exe 塞进 bin。--qmldir 让 QtQuick.Controls.Basic 等 QML 模块进安装树。
#
# 找不到 windeployqt 时必须直接失败：以前这里静默跳过，会打出一个没有 Qt 运行时/
# 平台插件的安装包——用户装完只会看到 Qt 的英文弹框，且没有任何线索。
if(WIN32)
    if(NOT WINDEPLOYQT_EXECUTABLE)
        message(FATAL_ERROR
            "找不到 windeployqt：Windows 安装包必须随包部署 Qt 运行时与 platforms/qwindows.dll。"
            "请确认 Qt 工具链完整（<Qt>/msvc2022_64/bin/windeployqt.exe）。")
    endif()
    install(CODE "
        set(_palune_bin \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_BINDIR}\")
        message(STATUS \"windeployqt --qmldir -> \${_palune_bin}\")
        execute_process(
            COMMAND \"${WINDEPLOYQT_EXECUTABLE}\" --qmldir \"${CMAKE_CURRENT_SOURCE_DIR}/qml\"
                    --no-compiler-runtime --dir \"\${_palune_bin}\" \"\${_palune_bin}/Palune.exe\"
            RESULT_VARIABLE _palune_wdq_result
            OUTPUT_VARIABLE _palune_wdq_out
            ERROR_VARIABLE _palune_wdq_err)
        if(NOT _palune_wdq_result EQUAL 0)
            # windeployqt 偶发返回 1 却只打一条 translations 警告（重跑就好），
            # 所以把它的输出带进报错，否则只能看到一个光秃秃的退出码。
            message(FATAL_ERROR \"windeployqt 部署 QML 模块失败：\${_palune_wdq_result}
\${_palune_wdq_out}
\${_palune_wdq_err}\")
        endif()
        # 安装树自检：缺了这些文件就打不出可启动的包，必须在这里失败而不是交给用户。
        foreach(_req
                \"\${_palune_bin}/Palune.exe\"
                \"\${_palune_bin}/Qt6Core.dll\"
                \"\${_palune_bin}/Qt6Gui.dll\"
                \"\${_palune_bin}/platforms/qwindows.dll\"
                \"\${_palune_bin}/qt.conf\"
                \"\${_palune_bin}/qml/QtQuick/qmldir\")
            if(NOT EXISTS \"\${_req}\")
                message(FATAL_ERROR \"安装树缺少必要文件：\${_req}\")
            endif()
        endforeach()
    ")

    # Qt 的软件 OpenGL 兜底 opengl32sw.dll（Mesa llvmpipe）。没有硬件 OpenGL 的机器
    # （远程桌面、虚拟显示适配器、太老的显卡）少了它只能弹
    # 「Failed to initialize graphics backend for OpenGL」然后退出。
    # windeployqt 只在这个 exe 直接导入 opengl32.dll 时才部署它，Palune 走 Qt 自己的
    # GL 入口，于是它被漏掉；本机 Qt 6.9.3 的安装包里也没有这个文件。
    # 取文件顺序：所用 Qt 的 bin → third_party/opengl-sw（来源与校验值见
    # third_party/MANIFEST.md），两处都没有就直接失败，不打出无硬件 GL 就开不了的包。
    get_filename_component(PALUNE_WDEPLOYQT_BIN "${WINDEPLOYQT_EXECUTABLE}" DIRECTORY)
    install(CODE "
        set(_palune_swgl \"\")
        foreach(_cand
                \"${PALUNE_WDEPLOYQT_BIN}/opengl32sw.dll\"
                \"${CMAKE_CURRENT_SOURCE_DIR}/third_party/opengl-sw/opengl32sw.dll\")
            if(NOT _palune_swgl AND EXISTS \"\${_cand}\")
                set(_palune_swgl \"\${_cand}\")
            endif()
        endforeach()
        if(NOT _palune_swgl)
            message(FATAL_ERROR
                \"找不到 opengl32sw.dll（软件 OpenGL 兜底）：所用 Qt 的 bin 与 third_party/opengl-sw 都没有。\"
                \"缺这个文件的包装到没有硬件 OpenGL 的机器上会直接打不开。\")
        endif()
        set(_palune_swgl_bin \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_BINDIR}\")
        execute_process(
            COMMAND \"${CMAKE_COMMAND}\" -E copy_if_different
                    \"\${_palune_swgl}\" \"\${_palune_swgl_bin}/opengl32sw.dll\"
            RESULT_VARIABLE _palune_swgl_result)
        if(NOT _palune_swgl_result EQUAL 0)
            message(FATAL_ERROR \"拷贝 opengl32sw.dll 失败：\${_palune_swgl_result}\")
        endif()
        message(STATUS \"软件 OpenGL 兜底 -> \${_palune_swgl_bin}/opengl32sw.dll（来源 \${_palune_swgl}）\")
    ")
endif()

# CPack：Windows 产出 NSIS 安装器与 MSI。
set(CPACK_PACKAGE_NAME "Palune")
set(CPACK_PACKAGE_VENDOR "Palune")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Palune 媒体播放器")
set(CPACK_PACKAGE_VERSION "${PALUNE_VERSION}")
set(CPACK_PACKAGE_INSTALL_DIRECTORY "Palune")
# 许可页必须给 RTF：中文纯文本在 NSIS/WiX 里会按代码页解码成乱码。
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/packaging/LICENSE.rtf")

if(WIN32)
    set(CPACK_PACKAGE_FILE_NAME "Palune-${PALUNE_VERSION}-win-x64")
    set(CPACK_NSIS_DISPLAY_NAME "Palune")
    set(CPACK_NSIS_PACKAGE_NAME "Palune")
    set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
    set(CPACK_NSIS_INSTALLED_ICON_NAME "bin\\\\Palune.exe")
    set(CPACK_NSIS_MUI_FINISHPAGE_RUN "bin\\\\Palune.exe")
    # 安装向导与卸载器图标用同一份品牌 ico（与 exe 图标同源，见 resources/brand）。
    set(CPACK_NSIS_MUI_ICON "${CMAKE_CURRENT_SOURCE_DIR}/resources/brand/palune.ico")
    set(CPACK_NSIS_MUI_UNIICON "${CMAKE_CURRENT_SOURCE_DIR}/resources/brand/palune.ico")
    # CPack 默认不为 bin 下的可执行文件建快捷方式，必须显式创建；
    # 开始菜单文件夹里同时放主程序和卸载项，桌面再放一份主程序。
    # NSIS 字符串用单引号，避免 CPackConfig.cmake 里双引号未转义导致语法错误。
    set(CPACK_NSIS_CREATE_ICONS_EXTRA
"CreateDirectory '$SMPROGRAMS\\\\Palune'
CreateShortCut '$SMPROGRAMS\\\\Palune\\\\Palune.lnk' '$INSTDIR\\\\bin\\\\Palune.exe'
CreateShortCut '$SMPROGRAMS\\\\Palune\\\\Uninstall Palune.lnk' '$INSTDIR\\\\uninstall.exe'
CreateShortCut '$DESKTOP\\\\Palune.lnk' '$INSTDIR\\\\bin\\\\Palune.exe'")
    set(CPACK_NSIS_DELETE_ICONS_EXTRA
"Delete '$SMPROGRAMS\\\\Palune\\\\Palune.lnk'
Delete '$SMPROGRAMS\\\\Palune\\\\Uninstall Palune.lnk'
RMDir '$SMPROGRAMS\\\\Palune'
Delete '$DESKTOP\\\\Palune.lnk'")
    # 安装后自检：文件全部落盘后确认关键组件在。安全软件拦截、磁盘写入失败都会让
    # platforms/qwindows.dll 缺失，用户随后只会看到 Qt 的英文弹框；这里在安装器里
    # 就把话说清楚，并留下 install-check.log 供支持人员定位。
    set(CPACK_NSIS_EXTRA_INSTALL_COMMANDS [=[
StrCpy $R0 ''
IfFileExists '$INSTDIR\\bin\\Palune.exe' palune_ck_exe
  StrCpy $R0 '$R0Palune.exe; '
palune_ck_exe:
IfFileExists '$INSTDIR\\bin\\Qt6Core.dll' palune_ck_core
  StrCpy $R0 '$R0Qt6Core.dll; '
palune_ck_core:
IfFileExists '$INSTDIR\\bin\\Qt6Gui.dll' palune_ck_gui
  StrCpy $R0 '$R0Qt6Gui.dll; '
palune_ck_gui:
IfFileExists '$INSTDIR\\bin\\Qt6Widgets.dll' palune_ck_widgets
  StrCpy $R0 '$R0Qt6Widgets.dll; '
palune_ck_widgets:
IfFileExists '$INSTDIR\\bin\\Qt6Qml.dll' palune_ck_qml
  StrCpy $R0 '$R0Qt6Qml.dll; '
palune_ck_qml:
IfFileExists '$INSTDIR\\bin\\Qt6Quick.dll' palune_ck_quick
  StrCpy $R0 '$R0Qt6Quick.dll; '
palune_ck_quick:
IfFileExists '$INSTDIR\\bin\\Qt6QuickControls2.dll' palune_ck_qc2
  StrCpy $R0 '$R0Qt6QuickControls2.dll; '
palune_ck_qc2:
IfFileExists '$INSTDIR\\bin\\qml\\QtQuick\\qmldir' palune_ck_qmldir
  StrCpy $R0 '$R0qml/QtQuick; '
palune_ck_qmldir:
IfFileExists '$INSTDIR\\bin\\platforms\\qwindows.dll' palune_ck_qwin
  StrCpy $R0 '$R0platforms/qwindows.dll; '
palune_ck_qwin:
IfFileExists '$INSTDIR\\bin\\qt.conf' palune_ck_conf
  StrCpy $R0 '$R0qt.conf; '
palune_ck_conf:
IfFileExists '$INSTDIR\\bin\\vcruntime140.dll' palune_ck_crt
  StrCpy $R0 '$R0vcruntime140.dll; '
palune_ck_crt:
IfFileExists '$INSTDIR\\bin\\libmpv-2.dll' palune_ck_mpv
  StrCpy $R0 '$R0libmpv-2.dll; '
palune_ck_mpv:
StrCmp $R0 '' palune_ck_ok
  FileOpen $R1 '$INSTDIR\\install-check.log' w
  FileWrite $R1 'Palune installation check failed. Missing: $R0'
  FileClose $R1
  SetErrorLevel 3
  ; 静默安装（/S）下弹框会永久阻塞，无人值守部署直接挂死；只写日志和退出码。
  IfSilent +2
  MessageBox MB_ICONSTOP|MB_OK 'Palune 安装不完整：缺少运行所需组件（$R0）。常见原因是安全软件拦截了安装过程，请把安装目录加入信任列表后重新安装。'
palune_ck_ok:
; 落盘齐全不代表能跑：再用 --version 真启动一次加载器（不建窗口），
; 早期 DLL 依赖缺失/损坏会在这里以非 0 退出码暴露，而不是留给用户双击时弹框。
; 注意：CPack 会把命令里的英文双引号转成分号，所以这里不用引号，
; 而是把 $OUTDIR 切到 bin 用相对路径启动（$INSTDIR 含空格也不受影响）。
SetOutPath '$INSTDIR\\bin'
ExecWait 'Palune.exe --version' $R1
StrCmp $R1 '0' palune_run_ok
  FileOpen $R2 '$INSTDIR\\install-check.log' w
  FileWrite $R2 'Palune.exe --version failed with exit code $R1'
  FileClose $R2
  SetErrorLevel 4
  IfSilent +2
  MessageBox MB_ICONSTOP|MB_OK 'Palune 已复制到安装目录，但程序无法启动（exit $R1）。请把安装目录加入安全软件信任列表后重新安装；仍然失败时请把 install-check.log 发给支持人员。'
palune_run_ok:
; 注册「双击媒体文件用 Palune 打开」所需的最小 HKCU 关联（仅当扩展名尚无默认处理程序时接管）。
ExecWait 'Palune.exe --register-associations' $R1
]=])
    # 卸载时清掉本安装写下的文件关联（只清理仍指向 Palune.Media 的项）。
    set(CPACK_NSIS_EXTRA_UNINSTALL_COMMANDS [=[
SetOutPath '$INSTDIR\\bin'
ExecWait 'Palune.exe --unregister-associations'
; SetOutPath 会改安装器进程的当前目录；停在 bin 会让后面删除 bin 目录时
; 因「目录是某进程的当前目录」而失败。执行完立刻挪到 TEMP。
SetOutPath '$TEMP'
]=])
    # MSI 的 ProductVersion 必须是纯数字版本，alpha 后缀交给文件名表达。
    set(CPACK_WIX_PRODUCT_GUID "5B0D3C11-7E10-4E1C-9A46-2C6C2C0A0F01")
    set(CPACK_WIX_UPGRADE_GUID "9E3A2D41-1B3F-4E57-8C2B-6F0A7D1C2E34")
    set(CPACK_WIX_PROGRAM_MENU_FOLDER "Palune")
elseif(APPLE)
    set(CPACK_PACKAGE_FILE_NAME "Palune-${PALUNE_VERSION}-macos-arm64")
endif()

include(CPack)

enable_testing()

add_executable(tst_version tests/unit/tst_version.cpp)
target_link_libraries(tst_version PRIVATE palune_core Qt6::Test)
add_test(NAME version COMMAND tst_version)

add_executable(tst_manifest tests/unit/tst_manifest.cpp)
target_link_libraries(tst_manifest PRIVATE palune_core Qt6::Test)
add_test(NAME manifest COMMAND tst_manifest)

# 更新通道：选中的通道必须就是实际下载用的地址（代理镜像曾被回落成直连）。
add_executable(tst_update tests/unit/tst_update.cpp)
target_link_libraries(tst_update PRIVATE palune_core Qt6::Test)
add_test(NAME update COMMAND tst_update)

add_executable(tst_settings tests/unit/tst_settings.cpp)
target_link_libraries(tst_settings PRIVATE palune_core Qt6::Test)
add_test(NAME settings COMMAND tst_settings)

add_executable(tst_theme tests/unit/tst_theme.cpp)
target_link_libraries(tst_theme PRIVATE palune_core Qt6::Test)
add_test(NAME theme COMMAND tst_theme)

# 窗口外框机制（4.9.0-beta8 / T-84）：外框弧交给 DWM 画，代价是只能取系统两档
# （ROUND 8 / ROUNDSMALL 4），且只有带 WS_THICKFRAME/WS_CAPTION 的窗口才画得出来。
# 这条判据钉住「想要 12 也只会画 8」与「无框样式必须回退」，改坏就是窗角直接见方。
add_executable(tst_surface tests/unit/tst_surface.cpp)
target_link_libraries(tst_surface PRIVATE palune_core Qt6::Test)
add_test(NAME surface COMMAND tst_surface)

add_executable(tst_media tests/unit/tst_media.cpp)
target_link_libraries(tst_media PRIVATE palune_core Qt6::Test)
add_test(NAME media COMMAND tst_media)

add_executable(tst_core tests/unit/tst_core.cpp)
target_link_libraries(tst_core PRIVATE palune_core Qt6::Test)
add_test(NAME core COMMAND tst_core)

add_executable(tst_actions tests/unit/tst_actions.cpp)
target_link_libraries(tst_actions PRIVATE palune_core Qt6::Test)
add_test(NAME actions COMMAND tst_actions)

# 播放队列：与「最近打开」分离的片单，新增/追加/排序/保存的行为判据。
add_executable(tst_playqueue tests/unit/tst_playqueue.cpp)
target_link_libraries(tst_playqueue PRIVATE palune_core Qt6::Test)
add_test(NAME playqueue COMMAND tst_playqueue)

# 倍速步进：加法 + 0.1 网格，判「按一次显示值就是属性值」且连按不漂。
add_executable(tst_speedstep tests/unit/tst_speedstep.cpp)
target_link_libraries(tst_speedstep PRIVATE palune_core Qt6::Test)
add_test(NAME speedstep COMMAND tst_speedstep)

# A-B 片段导出：区间判据 + 默认文件名（非法字符、扩展名、空标题）。
add_executable(tst_abexport tests/unit/tst_abexport.cpp)
target_link_libraries(tst_abexport PRIVATE palune_core Qt6::Test)
add_test(NAME abexport COMMAND tst_abexport)

# 迷你窗贴角吸附：四角 / 单边 / 阈值内不动 / 副屏原点 / 幂等 / 窗比屏大不动。
add_executable(tst_pipsnap tests/unit/tst_pipsnap.cpp)
target_link_libraries(tst_pipsnap PRIVATE palune_core Qt6::Test)
add_test(NAME pipsnap COMMAND tst_pipsnap)

# 适配器真机联调：未设置 PALUNE_LIVE_JELLYFIN_* 时自动跳过，不依赖网络。
add_executable(tst_adapter_live tests/unit/tst_adapter_live.cpp)
target_link_libraries(tst_adapter_live PRIVATE palune_core Qt6::Test)
add_test(NAME adapter_live COMMAND tst_adapter_live)

# Preferences 是配置持久化的唯一入口（QML 改设置 → 立即落盘）。
add_executable(tst_preferences tests/unit/tst_preferences.cpp)
target_link_libraries(tst_preferences PRIVATE palune_core Qt6::Test)
add_test(NAME preferences COMMAND tst_preferences)

# 媒体服务器适配器与媒体库服务：只连 127.0.0.1 回环 mock，不访问外网。
add_executable(tst_media_server tests/unit/tst_media_server.cpp)
target_link_libraries(tst_media_server PRIVATE palune_core Qt6::Test)
add_test(NAME media_server COMMAND tst_media_server)

# 单实例守卫：同一实例键只能被一个 guard 占用，第二实例的转发能被主实例收到。
add_executable(tst_single_instance tests/unit/tst_single_instance.cpp)
target_link_libraries(tst_single_instance PRIVATE palune_core Qt6::Test)
add_test(NAME single_instance COMMAND tst_single_instance)

# 文件关联：注册到隔离的 HKCU 测试子键，验证 ProgID/OpenWith/SupportedTypes 与清理。
add_executable(tst_file_associations tests/unit/tst_file_associations.cpp)
target_link_libraries(tst_file_associations PRIVATE palune_core Qt6::Test)
add_test(NAME file_associations COMMAND tst_file_associations)

# 播放队列的「监控播放文件夹」：扫描口径（递归、跳过隐藏/缩略图/回收站、自然序、上限）。
add_executable(tst_queuewatch tests/unit/tst_queuewatch.cpp)
target_link_libraries(tst_queuewatch PRIVATE palune_core Qt6::Test)
add_test(NAME queuewatch COMMAND tst_queuewatch)

# 拖入目录 / 粘贴路径：递归展开、自然序、去重、上限、引号与 file:// 解析。
add_executable(tst_droppaths tests/unit/tst_droppaths.cpp)
target_link_libraries(tst_droppaths PRIVATE palune_core Qt6::Test)
add_test(NAME droppaths COMMAND tst_droppaths)

# 在线字幕搜索：片名解析、候选打分、落盘命名、OpenSubtitles 响应解析，全部纯逻辑。
add_executable(tst_subtitlesearch tests/unit/tst_subtitlesearch.cpp)
target_link_libraries(tst_subtitlesearch PRIVATE palune_core Qt6::Test)
add_test(NAME subtitlesearch COMMAND tst_subtitlesearch)

# 字幕记忆：片源 → 上次用过的字幕，路径优先、同名同大小兜底，落盘与裁剪。
add_executable(tst_subtitlememory tests/unit/tst_subtitlememory.cpp)
target_link_libraries(tst_subtitlememory PRIVATE palune_core Qt6::Test)
add_test(NAME subtitlememory COMMAND tst_subtitlememory)

# 内嵌字幕自动选中 + 截图标志：纯逻辑必跑，真机部分缺 libmpv/样本时跳过。
add_executable(tst_subtitle_autoselect tests/unit/tst_subtitle_autoselect.cpp)
target_link_libraries(tst_subtitle_autoselect PRIVATE palune_core Qt6::Test)
add_test(NAME subtitle_autoselect COMMAND tst_subtitle_autoselect)

# 时间点书签：按片存、按时间排序、同处去重、搬目录靠同名同大小认回。
add_executable(tst_bookmarks tests/unit/tst_bookmarks.cpp)
target_link_libraries(tst_bookmarks PRIVATE palune_core Qt6::Test)
add_test(NAME bookmarks COMMAND tst_bookmarks)

# 剧集续播挑选（B3）：看了一半 → 已看完给下一集 → 全没看从第一集 → 全看完不给按钮。
add_executable(tst_seriesresume tests/unit/tst_seriesresume.cpp)
target_link_libraries(tst_seriesresume PRIVATE palune_core Qt6::Test)
add_test(NAME seriesresume COMMAND tst_seriesresume)

# 本地观看历史：续播位置只记秒数，「看完没看完」要单独一份，纯本地用法才闭环。
add_executable(tst_watchhistory tests/unit/tst_watchhistory.cpp)
target_link_libraries(tst_watchhistory PRIVATE palune_core Qt6::Test)
add_test(NAME watchhistory COMMAND tst_watchhistory)

# 直播判定：界面按它决定是否收起定位、显示「直播中」，边界由单测钉住。
add_executable(tst_live_detection tests/unit/tst_live_detection.cpp)
target_link_libraries(tst_live_detection PRIVATE palune_core Qt6::Test)
add_test(NAME live_detection COMMAND tst_live_detection)

# 循环档位与跳片头/片尾的判定：「按了没反应」和「循环停不下来」都出在这里。
add_executable(tst_playback_polish tests/unit/tst_playback_polish.cpp)
target_link_libraries(tst_playback_polish PRIVATE palune_core Qt6::Test)
add_test(NAME playback_polish COMMAND tst_playback_polish)

# QML 侧判据的回归：列预算（ListColumns.js）与挤压门槛（Dock.js）只有截图能证明
# 「这一次对了」，证明不了「下次改列宽还对」。这里把两个 .js 直接交给 QJSEngine 求值，
# 按界面上的真实读数钉住——列算错、门槛放松都会红。
add_executable(tst_docklayout tests/unit/tst_docklayout.cpp)
target_link_libraries(tst_docklayout PRIVATE palune_core Qt6::Test Qt6::Qml)
add_test(NAME docklayout COMMAND tst_docklayout)
set_tests_properties(subtitle_autoselect PROPERTIES ENVIRONMENT
    "QT_QPA_PLATFORM=offscreen;PALUNE_CONFIG_DIR=${CMAKE_BINARY_DIR}/qa/cfg-subauto")

# 进度条「松手之后该显示哪里」（SeekScrub.js）。这个缺陷截图拍不到：弹回旧位置与
# 跳到新位置只隔几十毫秒，走查只抓稳定态，ctest 此前一条都报不出来。
add_executable(tst_seekscrub tests/unit/tst_seekscrub.cpp)
target_link_libraries(tst_seekscrub PRIVATE palune_core Qt6::Test Qt6::Qml)
add_test(NAME seekscrub COMMAND tst_seekscrub)

# 非控件区拖窗阈值（WindowDrag.js）：不过阈值保住单击/双击/右键/滚轮，
# 过阈值才进系统移动；右键/全屏/重复触发都不能误拖。
add_executable(tst_windowdrag tests/unit/tst_windowdrag.cpp)
target_link_libraries(tst_windowdrag PRIVATE palune_core Qt6::Test Qt6::Qml)
add_test(NAME windowdrag COMMAND tst_windowdrag)

# 播放列表「什么时候该在屏幕上」（QueueDock.js）。四个布尔输入加一个保护窗，16 面组合，
# 故障形态都是「某一种组合下不该出现却出现了」，且只活一次指针移动，截图与走查都抓不到。
add_executable(tst_queuedock tests/unit/tst_queuedock.cpp)
target_link_libraries(tst_queuedock PRIVATE palune_core Qt6::Test Qt6::Qml)
add_test(NAME queuedock COMMAND tst_queuedock)

# 「表面该不该在」（ShowModel.js）：面板状态、空态卡、两条带、窗控三键与自动隐藏前提。
add_executable(tst_showmodel tests/unit/tst_showmodel.cpp)
target_link_libraries(tst_showmodel PRIVATE palune_core Qt6::Test Qt6::Qml)
add_test(NAME showmodel COMMAND tst_showmodel)

# 进度条缩略图：冷取必须出图，首张后沿移动方向预热，相邻格再问应直接命中缓存。
add_executable(tst_seekthumb tests/unit/tst_seekthumb.cpp)
target_link_libraries(tst_seekthumb PRIVATE palune_core Qt6::Test)
add_test(NAME seekthumb COMMAND tst_seekthumb)

# 所有测试程序一律获得与 Palune 同等的部署：Qt DLL、platforms 插件、Qt6Test.dll、
# CRT、qt.conf、运行时库。它们和 Palune.exe 同目录，同样会被直接双击。
foreach(_tst_target tst_version tst_manifest tst_settings tst_theme tst_media tst_core
                     tst_actions tst_playqueue tst_speedstep tst_abexport tst_pipsnap tst_adapter_live tst_preferences tst_media_server
                     tst_single_instance tst_file_associations tst_subtitle_autoselect tst_queuewatch
                     tst_droppaths tst_subtitlesearch tst_subtitlememory tst_seriesresume tst_watchhistory
                     tst_live_detection tst_playback_polish tst_docklayout tst_surface tst_seekscrub
                     tst_windowdrag tst_queuedock tst_showmodel tst_seekthumb)
    palune_deploy_dependencies(${_tst_target})
endforeach()

# 构建树依赖完整性静态检查：逐个 exe 解析导入表，同目录缺任何非系统 DLL 即失败。
# CI 会跑它；本地也可以 cmake --build build --target check_exe_deps。
find_package(Python3 COMPONENTS Interpreter QUIET)
if(WIN32 AND Python3_Interpreter_FOUND)
    add_custom_target(check_exe_deps
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/ci/check_exe_deps.py"
                --root "$<TARGET_FILE_DIR:Palune>"
        COMMENT "检查构建树内所有 exe 的同目录依赖完整性"
        VERBATIM)
    add_dependencies(check_exe_deps Palune
                     tst_version tst_manifest tst_settings tst_theme tst_media tst_core
                     tst_actions tst_playqueue tst_speedstep tst_abexport tst_pipsnap tst_adapter_live tst_preferences tst_media_server
                     tst_single_instance tst_file_associations tst_subtitle_autoselect tst_queuewatch
                     tst_droppaths tst_subtitlesearch tst_subtitlememory tst_seriesresume tst_watchhistory
                     tst_live_detection tst_playback_polish tst_docklayout tst_surface tst_seekscrub
                     tst_windowdrag tst_queuedock tst_showmodel tst_seekthumb)
endif()

# QML 启动自检：逐个加载 qrc 里的 QML，任何“属性名写错/类型缺失”都会让
# 整个窗口起不来；把它挡在出包与发布之前，而不是等用户双击时才发现。
if(WIN32)
    add_test(NAME qml_check COMMAND Palune --qml-check
             --report "${CMAKE_BINARY_DIR}/qml-check.json")
    set_tests_properties(qml_check PROPERTIES TIMEOUT 120
                         ENVIRONMENT "PALUNE_CONFIG_DIR=${CMAKE_BINARY_DIR}/qa/cfg-qmlcheck")
endif()
