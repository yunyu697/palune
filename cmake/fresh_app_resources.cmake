# 构建前自检：QML/资源内容是否比 rcc 产物新（4.9.0 / T-82）。
#
# 为什么需要它：VS 生成器不把单个 .qml 的内容变更当成 rcc 的依赖，改了菜单代码
# 只 --build 会报「已是最新」，exe 里嵌的还是上一版界面（差点把旧界面打成安装包）。
# 做法只有一个方向：源头比产物新，就删掉产物 —— 产物缺失，rcc 必然重跑。
# 反方向（touch 产物）会把过期内容标成最新，rcc 直接跳过，界面永远停在旧版（实测踩过）。
if(NOT EXISTS "${APP_RES_OUT}")
  return()
endif()

set(_newest "")
foreach(_dir "${APP_RES_QML_DIR}" "${APP_RES_ASSET_DIR}")
  if(NOT EXISTS "${_dir}")
    continue()
  endif()
  file(GLOB_RECURSE _files "${_dir}/*")
  foreach(_f IN LISTS _files)
    file(TIMESTAMP "${_f}" _t "%Y%m%d%H%M%S" UTC)
    if(_t GREATER _newest)
      set(_newest "${_t}")
    endif()
  endforeach()
endforeach()

if(_newest STREQUAL "")
  return()
endif()

file(TIMESTAMP "${APP_RES_OUT}" _out "%Y%m%d%H%M%S" UTC)
if(_newest GREATER _out)
  file(REMOVE "${APP_RES_OUT}")
  message(STATUS "QML/资源比 rcc 产物新 → 已删除过期 qrc_app_resources.cpp，rcc 将重跑")
endif()
