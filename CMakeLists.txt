# ============================================================================
# astro_root6lite — AstroRoot 5.0 -> ROOT 6.43, lite port
# ============================================================================
cmake_minimum_required(VERSION 3.20)

# 版本号：VERSION.md 的 MAJ/MIN/PAT（cx 项目同款格式）
file(READ "VERSION.md" ver)
string(REGEX MATCH "MAJ ([0-9]*)" _ ${ver})
set(CX_VER_MAJ ${CMAKE_MATCH_1}) # major
string(REGEX MATCH "MIN ([0-9]*)" _ ${ver})
set(CX_VER_MIN ${CMAKE_MATCH_1}) # minor
string(REGEX MATCH "PAT ([0-9]*)" _ ${ver})
set(CX_VER_PAT ${CMAKE_MATCH_1}) # patch
set(CX_VER_SS ${CX_VER_MAJ}.${CX_VER_MIN}.${CX_VER_PAT})
message(STATUS "Version: ${CX_VER_SS}")

project(astro_root6lite VERSION ${CX_VER_SS} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)  # for clangd
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_MACOSX_RPATH ON)
# 装好的可执行经 @rpath 找 libastroROOT.dylib（默认 install 会剥掉 rpath，实测踩过）。
# 注意：CMAKE_INSTALL_RPATH 在 add_executable 时就被读走初始化目标属性——必须放在
# 所有 target 之前，放 install() 附近太晚（实测踩过：装完二进制无 LC_RPATH）。
# INSTALL_RPATH 是整表替换（不是追加）：除本库外还要带上 ROOT 库目录，否则装好的
# 二进制找不到 libGui.so 等（实测踩过，第二发）。
set(CMAKE_INSTALL_RPATH "$ENV{HOME}/software/install/lib" "$<TARGET_FILE_DIR:ROOT::Core>")
if(NOT CMAKE_BUILD_TYPE)               # cx 同款默认 Release（-DCMAKE_BUILD_TYPE=Debug 可覆盖）
   set(CMAKE_BUILD_TYPE Release)
endif()
# 布局（cx 风格）：不做 OUTPUT_DIRECTORY 重定向——可执行/库/pcm/rootmap 全在构建目录
# （本仓库约定构建目录 = tmp/build）；bin/lib 分离由下方 install() 完成。

# ccache 编译缓存（通用可选，纯构建层、源码零侵入）：装了自动启用，没装零影响；
# 命令行显式 -DCMAKE_CXX_COMPILER_LAUNCHER=... 时以命令行为准
find_program(CCACHE_PROGRAM ccache)
if(CCACHE_PROGRAM AND NOT CMAKE_C_COMPILER_LAUNCHER AND NOT CMAKE_CXX_COMPILER_LAUNCHER)
   set(CMAKE_C_COMPILER_LAUNCHER   "${CCACHE_PROGRAM}")
   set(CMAKE_CXX_COMPILER_LAUNCHER "${CCACHE_PROGRAM}")
   message(STATUS "ccache: ${CCACHE_PROGRAM} (编译缓存已启用)")
else()
   message(STATUS "ccache: 未启用（可选，brew install ccache）")
endif()

# 外部依赖（都已就位，见 DEPS_ANALYSIS.md §2）：
#   ROOT 6.43.01  ~/software/ROOT/install
#   cfitsio 4.7.0 / readline 8.3 / wcslib 8.10  Homebrew
#   wcslib 8.10    Homebrew（image_lib 的 wcs 能力来源，不用 5.0 捆绑的 libwcs 旧库）

find_package(ROOT REQUIRED CONFIG)
message(STATUS "ROOT ${ROOT_VERSION} (rootcling: ${ROOT_rootcling_CMD})")

# ----------------------------------------------------------------------------
# M1 pil — Parameter Interface Library 2.2.1（出处/裁剪/宏集见 pil/README.md）
# ----------------------------------------------------------------------------
# 先找 Homebrew（SDK 里那个是 libedit 兼容桩，不是真 readline），找不到再回退系统路径
find_path(READLINE_INCLUDE_DIR readline/readline.h
          PATHS /opt/homebrew/opt/readline/include /usr/local/opt/readline/include
          NO_DEFAULT_PATH)
find_library(READLINE_LIBRARY NAMES readline
             PATHS /opt/homebrew/opt/readline/lib /usr/local/opt/readline/lib
             NO_DEFAULT_PATH)
if(NOT READLINE_INCLUDE_DIR OR NOT READLINE_LIBRARY)   # 非 brew 机器的兜底
  find_path(READLINE_INCLUDE_DIR readline/readline.h)
  find_library(READLINE_LIBRARY NAMES readline)
endif()
message(STATUS "readline: ${READLINE_LIBRARY} (${READLINE_INCLUDE_DIR})")

add_library(pil STATIC pil/pil.c pil/pil_error.c pil/pil_sys.c)
set_property(TARGET pil PROPERTY C_STANDARD 99)   # 2002 年代 ANSI C，锁在 C99
target_include_directories(pil PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/pil)
target_include_directories(pil SYSTEM PUBLIC ${READLINE_INCLUDE_DIR})
target_compile_definitions(pil PUBLIC HAVE_READLINE_LIBS)  # PUBLIC：pil.h 守卫需要
target_link_libraries(pil PUBLIC ${READLINE_LIBRARY})

# M1 冒烟测试：默认值 / 命令行覆盖 / SPR 5023("0." 合法实数) 三个用例
add_executable(smoke_pil tests/smoke_pil.c)
target_link_libraries(smoke_pil PRIVATE pil)
# .par 拷进构建目录：裸跑 tmp/build/smoke_pil 时 pil 在 cwd 找 <程序名>.par
# （机制模仿 ~/work6/simulation/G4new 的 file(COPY ... DESTINATION ./)；COPYONLY 版
#  额外保证 .par 改动自动触发重新拷贝。源文件始终以 tests/ 为准，pil 无 learn 写回风险）
configure_file(tests/smoke_pil.par ${CMAKE_BINARY_DIR}/smoke_pil.par COPYONLY)

# ----------------------------------------------------------------------------
# M2 tf_container — TF 数据模型 + ROOT/FITS/ASRO 三后端 I/O（PORT_EVAL §1 修复清单）
# 目标名 astroROOT → libastroROOT.dylib（astro 太通用易撞名，2026-12-20 改名；M4/M5 的 image_lib/astro_lib 并入此库）
# ----------------------------------------------------------------------------
find_path(CFITSIO_INCLUDE_DIR fitsio.h
          PATHS /opt/homebrew/opt/cfitsio/include /usr/local/opt/cfitsio/include
          NO_DEFAULT_PATH)
find_library(CFITSIO_LIBRARY cfitsio
             PATHS /opt/homebrew/opt/cfitsio/lib /usr/local/opt/cfitsio/lib
             NO_DEFAULT_PATH)
if(NOT CFITSIO_INCLUDE_DIR OR NOT CFITSIO_LIBRARY)   # 非 brew 机器的兜底
  find_path(CFITSIO_INCLUDE_DIR fitsio.h)
  find_library(CFITSIO_LIBRARY cfitsio)
endif()
message(STATUS "cfitsio: ${CFITSIO_LIBRARY} (${CFITSIO_INCLUDE_DIR})")

set(TF_CONTAINER ${CMAKE_CURRENT_SOURCE_DIR}/tf_container)
set(TF_SOURCES
    tf_container/TFError.cxx        tf_container/TFHeader.cxx
    tf_container/TFIOElement.cxx    tf_container/TFNameConvert.cxx
    tf_container/TFVirtualIO.cxx    tf_container/TFRootIO.cxx
    tf_container/TFFitsIO.cxx       tf_container/TFFitsTblIO.cxx
    tf_container/TFFitsImgIO.cxx
    tf_container/TFAsroFile.cxx     tf_container/TFAsroIO.cxx     tf_container/TFAsroMap.cxx
    tf_container/TFTable.cxx        tf_container/TFColumn.cxx     tf_container/TFRowIterator.cxx
    tf_container/TFGroup.cxx        tf_container/TFFilePath.cxx
    tf_container/TFGroupIterator.cxx tf_container/TFNameSelect.cxx
    tf_container/TFImage.cxx)

# 4 个字典并入一个共享库：MULTIDICT 模式（先建 G__astroROOT 聚合目标）。
# MODULE=astroROOT 让宏自动继承目标的 include/编译定义；NOINSTALL 关掉宏内嵌的
# install()（它依赖 ROOT 项目内部变量，在外部工程必炸）。
# pcm 由宏经 -s <lib 路径> 直接写进构建目录（与 dylib 同目录要求天然满足）。
add_library(astroROOT SHARED ${TF_SOURCES})
set_target_properties(astroROOT PROPERTIES OUTPUT_NAME astroROOT)
# cx 款 VERSION/SOVERSION（libastro.6.0.0.dylib + 符号链接）等 M5 打包时再加：
# rootmap/pcm 生成链路对库文件名敏感，先把已验证的字典链保持原样

# 每个字典的头清单（宏调用与下面 rootmap 重建共用）
set(TFdict_HDRS  ${TF_CONTAINER}/TFError.h ${TF_CONTAINER}/TFHeader.h
    ${TF_CONTAINER}/TFIOElement.h ${TF_CONTAINER}/TFRootIO.h
    ${TF_CONTAINER}/TFFitsIO.h ${TF_CONTAINER}/TFAsroIO.h
    ${TF_CONTAINER}/TFAsroFile.h ${TF_CONTAINER}/TFTable.h
    ${TF_CONTAINER}/TFGroup.h ${TF_CONTAINER}/TFRowIterator.h
    ${TF_CONTAINER}/TFNameConvert.h)
set(TFcoldict_HDRS ${TF_CONTAINER}/TFColumn.h ${TF_CONTAINER}/TFGroup.h)
set(TFimgdict_HDRS ${TF_CONTAINER}/TFImage.h)
set(TFstrdict_HDRS)

add_custom_target(G__astroROOT)
ROOT_GENERATE_DICTIONARY(TFdict    ${TFdict_HDRS}  LINKDEF ${TF_CONTAINER}/TFLinkDef.h
    MODULE astroROOT MULTIDICT NOINSTALL)
ROOT_GENERATE_DICTIONARY(TFcoldict ${TFcoldict_HDRS} LINKDEF ${TF_CONTAINER}/TFColLinkDef.h
    MODULE astroROOT MULTIDICT NOINSTALL)
ROOT_GENERATE_DICTIONARY(TFimgdict ${TFimgdict_HDRS} LINKDEF ${TF_CONTAINER}/TFImgLinkDef.h
    MODULE astroROOT MULTIDICT NOINSTALL)
ROOT_GENERATE_DICTIONARY(TFstrdict LINKDEF ${TF_CONTAINER}/TFTStringLinkDef.h
    MODULE astroROOT MULTIDICT NOINSTALL)

# 宏在 MODULE 模式下为每个字典建 OBJECT 库并自动挂进 astroROOT（不能 target_sources 重复编）
add_dependencies(astroROOT G__astroROOT)
target_include_directories(astroROOT PUBLIC ${TF_CONTAINER} ${CFITSIO_INCLUDE_DIR})
# §1.2-⑤：TFTable::MakeGraph 用 TGraphErrors/TAxis（Graf/Gpad/Hist）；MakeTree 用 TTree（Tree）
target_link_libraries(astroROOT PUBLIC ROOT::Core ROOT::RIO ROOT::Graf ROOT::Gpad ROOT::Hist
                                   ROOT::Tree ${CFITSIO_LIBRARY})

# —— 完整 rootmap ——
# 宏的 4 次 -rmf 全写同一文件互相覆盖（只剩 imgdict 条目）；POST_BUILD 按 4 个字典
# 分别生成独立 rootmap（ROOT 扫描动态路径下所有 *.rootmap，无需合并成一）
set(TF_B ${CMAKE_CURRENT_BINARY_DIR})
add_custom_command(TARGET astroROOT POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E rm -f ${CMAKE_BINARY_DIR}/libastroROOT32.rootmap
            ${CMAKE_BINARY_DIR}/libastroROOT_rdict.pcm
    COMMAND ${CMAKE_COMMAND} -E env SDKROOT=
            ${ROOT_rootcling_CMD} -v0 -f ${TF_B}/rmg_TFdict.cxx -s $<TARGET_FILE:astroROOT>
            -I${TF_CONTAINER} -I${CFITSIO_INCLUDE_DIR}
            ${TFdict_HDRS} ${TF_CONTAINER}/TFLinkDef.h
            -rmf ${CMAKE_BINARY_DIR}/libastroROOT_TFdict.rootmap -rml $<TARGET_FILE_NAME:astroROOT>
    COMMAND ${CMAKE_COMMAND} -E env SDKROOT=
            ${ROOT_rootcling_CMD} -v0 -f ${TF_B}/rmg_TFcoldict.cxx -s $<TARGET_FILE:astroROOT>
            -I${TF_CONTAINER} -I${CFITSIO_INCLUDE_DIR}
            ${TFcoldict_HDRS} ${TF_CONTAINER}/TFColLinkDef.h
            -rmf ${CMAKE_BINARY_DIR}/libastroROOT_TFcoldict.rootmap -rml $<TARGET_FILE_NAME:astroROOT>
    COMMAND ${CMAKE_COMMAND} -E env SDKROOT=
            ${ROOT_rootcling_CMD} -v0 -f ${TF_B}/rmg_TFimgdict.cxx -s $<TARGET_FILE:astroROOT>
            -I${TF_CONTAINER} -I${CFITSIO_INCLUDE_DIR}
            ${TFimgdict_HDRS} ${TF_CONTAINER}/TFImgLinkDef.h
            -rmf ${CMAKE_BINARY_DIR}/libastroROOT_TFimgdict.rootmap -rml $<TARGET_FILE_NAME:astroROOT>
    COMMAND ${CMAKE_COMMAND} -E env SDKROOT=
            ${ROOT_rootcling_CMD} -v0 -f ${TF_B}/rmg_TFstrdict.cxx -s $<TARGET_FILE:astroROOT>
            -I${TF_CONTAINER} -I${CFITSIO_INCLUDE_DIR}
            ${TF_CONTAINER}/TFTStringLinkDef.h
            -rmf ${CMAKE_BINARY_DIR}/libastroROOT_TFstrdict.rootmap -rml $<TARGET_FILE_NAME:astroROOT>
    COMMENT "astroROOT: 重建 4 份完整 rootmap")

# M2 冒烟：三后端(.root/.fits/.asro)写出→读回比对 + 迭代器多周期（PORT_EVAL §1.6 三问题）
add_executable(smoke_tf tests/smoke_tf.cxx)
target_link_libraries(smoke_tf PRIVATE astroROOT)
set_target_properties(smoke_tf PROPERTIES BUILD_RPATH ${CMAKE_BINARY_DIR})

# ----------------------------------------------------------------------------
# M3 param_gui_lib — .par 参数 GUI 窗口库（2002-2005 ISDC；无 ClassDef → 无字典）
# 依赖：ROOT Gui + pil(param_api 直接调 PILInit/PILSpecialMode) + astroROOT(w_text 用 TFFileIter)
# ----------------------------------------------------------------------------
add_library(param_gui_lib STATIC
    param_gui_lib/main_window.cpp param_gui_lib/param_api.cpp param_gui_lib/tools.cpp
    param_gui_lib/w_combobox.cpp  param_gui_lib/w_folder.cpp  param_gui_lib/w_text.cpp
    param_gui_lib/w_window.cpp    param_gui_lib/widget.cpp)
target_include_directories(param_gui_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/param_gui_lib)
target_link_libraries(param_gui_lib PUBLIC ROOT::Gui ROOT::Graf ROOT::Gpad ROOT::Hist
                                           pil astroROOT)
# 静态库不 install（.a 运行期不需要 + libparam_gui_lib 通用名易撞，用户 2026-12-20）
file(GLOB PG_HEADERS ${CMAKE_CURRENT_SOURCE_DIR}/param_gui_lib/*.h)
# 头也不装（用户 2026-12-20）：.a 不装 → 装出去的头没人能链（include 得了链接不了）；
# 自家 app 走源码树 include，不经 install 树。param_api.h 也是通用名。
# install(FILES ${PG_HEADERS} DESTINATION include/param_gui_lib)

# M3 冒烟：自动模式打断事件循环验证建窗；manual 模式人工点 Run（屏幕确认 DoD）
add_executable(smoke_pgui tests/smoke_pgui.cpp)
target_link_libraries(smoke_pgui PRIVATE param_gui_lib)
configure_file(tests/smoke_pgui.par ${CMAKE_BINARY_DIR}/smoke_pgui.par COPYONLY)

# ----------------------------------------------------------------------------
# M4 image_lib — AstroImage(TASImage 派生) + 区域标注 + wcslib 兼容层
# AstroRoot 原调 WCSTools libwcs（无 brew 库）→ wcs_compat.h/.cxx 兼容层用
# brew wcslib 实现同 API（wcsccs 坐标转换 + wcs.h 内置极点常量表，§4）
# ----------------------------------------------------------------------------
find_path(WCSLIB_INCLUDE_DIR wcs.h
          PATHS /opt/homebrew/opt/wcslib/include /usr/local/opt/wcslib/include
          PATH_SUFFIXES wcslib wcslib-8.10 wcslib-9.0 wcslib-9.1 wcslib-9.2
          NO_DEFAULT_PATH)
find_library(WCSLIB_LIBRARY wcs
             PATHS /opt/homebrew/opt/wcslib/lib /usr/local/opt/wcslib/lib
             NO_DEFAULT_PATH)
if(NOT WCSLIB_INCLUDE_DIR OR NOT WCSLIB_LIBRARY)   # 非 brew 机器兜底
  find_path(WCSLIB_INCLUDE_DIR wcs.h PATH_SUFFIXES wcslib)
  find_library(WCSLIB_LIBRARY wcs)
endif()
message(STATUS "wcslib: ${WCSLIB_LIBRARY} (${WCSLIB_INCLUDE_DIR})")

add_library(image_lib STATIC
    image_lib/astroImage.cxx image_lib/astroRegion.cxx image_lib/readRegion.cxx
    image_lib/wcs_compat.cxx image_lib/wcs_compat_wcslib.cxx)
# 库文件名带 astroROOT 防通用名撞车（libimage*.a 太通用，2026-12-20）：libastroROOT_image.a
set_target_properties(image_lib PROPERTIES OUTPUT_NAME astroROOT_image)
# astroImage.h include TF 头——字典宏只读本目标的 INCLUDE_DIRECTORIES（不继承
# astroROOT 的 transitives），故这里显式重复声明
target_include_directories(image_lib PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/image_lib ${TF_CONTAINER} ${CFITSIO_INCLUDE_DIR})
set(IMG_HEADERS ${CMAKE_CURRENT_SOURCE_DIR}/image_lib/astroImage.h
                ${CMAKE_CURRENT_SOURCE_DIR}/image_lib/astroRegion.h)
# 单字典不用 MULTIDICT（那是多字典共库的模式）→ pcm 按库名生成
# libastroROOT_image_rdict.pcm，不再带字典名尾巴（用户 2026-12-20：太长）
ROOT_GENERATE_DICTIONARY(astroROOTimgdict ${IMG_HEADERS}
    LINKDEF ${CMAKE_CURRENT_SOURCE_DIR}/image_lib/imageLinkDef.h
    MODULE image_lib NOINSTALL)
# TASImage 在 ROOT::ASImage；astroRegion 的 gVirtualX/Buttons 需 Gui；
# wcs_compat.cxx 的 <wcs.h> 需 wcslib 版本目录（image_lib 目录无同名头，无碰撞）
target_link_libraries(image_lib PUBLIC astroROOT ${WCSLIB_LIBRARY}
                                PUBLIC ROOT::ASImage ROOT::Gui)
target_include_directories(image_lib PUBLIC ${WCSLIB_INCLUDE_DIR})

# 宏自产的合并 rootmap 清掉，POST_BUILD 重生成单字典完整 rootmap
# （静态库用户由可执行/上层共享库承载符号，rootmap 供 interactive ROOT 找 pcm；
#  注意 libastroROOT_image_rdict.pcm 现在是正式产物，不能 rm）
add_custom_command(TARGET image_lib POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E rm -f
            ${CMAKE_BINARY_DIR}/libastroROOT_image32.rootmap
            ${CMAKE_BINARY_DIR}/libastroROOT_image.rootmap
            ${CMAKE_BINARY_DIR}/libimage_lib32.rootmap    # 改名前遗留，防旧缓存
    COMMAND ${CMAKE_COMMAND} -E env SDKROOT=
            ${ROOT_rootcling_CMD} -v0 -f ${CMAKE_CURRENT_BINARY_DIR}/astroROOTimgdict_rmg.cxx
            -s $<TARGET_FILE:image_lib>
            -I${CMAKE_CURRENT_SOURCE_DIR}/image_lib
            -I${TF_CONTAINER} -I${CFITSIO_INCLUDE_DIR} -I${WCSLIB_INCLUDE_DIR}
            ${IMG_HEADERS} ${CMAKE_CURRENT_SOURCE_DIR}/image_lib/imageLinkDef.h
            -rmf ${CMAKE_BINARY_DIR}/libastroROOT_imgdict.rootmap
                 -rml $<TARGET_FILE_NAME:image_lib>
    COMMENT "image_lib: 重建完整 rootmap")

# M4 冒烟：携带 libwcs 数学验证 + AstroImage(fitsfile) WCS 路径（batch canvas）
add_executable(smoke_image tests/smoke_image.cxx)
target_link_libraries(smoke_image PRIVATE image_lib)
set_target_properties(smoke_image PROPERTIES BUILD_RPATH ${CMAKE_BINARY_DIR})

# ----------------------------------------------------------------------------
# tests/ —— 与上游无关的移植验收程序，ctest 统一入口：
#   ctest --test-dir tmp/build --output-on-failure
# （也可手动跑 tmp/build/smoke_*；smoke_tf 输出固定进 tmp/smoke_tf）
# ----------------------------------------------------------------------------
enable_testing()
# smoke_pil 的 q 参数要吃一个换行（取默认值）→ sh 包一层喂 stdin
add_test(NAME smoke_pil
         COMMAND /bin/sh -c "printf '\\n' | \"$<TARGET_FILE:smoke_pil>\""
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}/tests)
# pil 经 PFILES 找 <程序名>.par（冒烟用例在 tests/，且该段必须可写——pil 会回写）
set_tests_properties(smoke_pil PROPERTIES ENVIRONMENT "PFILES=${CMAKE_SOURCE_DIR}/tests")
add_test(NAME smoke_tf COMMAND smoke_tf
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})   # 输出 tmp/smoke_tf，不碰源码树
add_test(NAME smoke_pgui COMMAND smoke_pgui
         WORKING_DIRECTORY ${CMAKE_BINARY_DIR})   # .par 在构建目录（configure_file 拷入）
add_test(NAME smoke_image COMMAND smoke_image
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})   # 输出 tmp/smoke_image，不碰源码树

# ----------------------------------------------------------------------------
# M5 apps ×8 —— astro_lib 不移植（5.0 里就是空壳字典：LinkDef 仅 "all globals"，
# PORT_EVAL §5）；CLI ×5 走 pil 参数，GUI ×3（astroroot=TRint 壳 / astro_image /
# param_gui）。.par/.txt configure_file 拷进构建目录（pil 从 cwd/PFILES 找）
# ----------------------------------------------------------------------------
set(APPS ${CMAKE_CURRENT_SOURCE_DIR}/apps)

# 工具 ×6（include param_api.h：--gui 时弹参数窗；默认走 PILInit 纯 CLI。
# 链 param_gui_lib + astroROOT + pil 显式声明，不依赖 transitives）
foreach(A tf2tree tree2tf tfconvert tfdump tfasro_map astro_image)
  add_executable(${A} apps/${A}/${A}.cxx)
  target_include_directories(${A} PRIVATE ${APPS}/${A})   # tfdump.h 私有头
  target_link_libraries(${A} PRIVATE param_gui_lib astroROOT pil)
  foreach(EXT par txt)                      # 存在才拷（astroroot 类无 par）
    if(EXISTS ${APPS}/${A}/${A}.${EXT})
      configure_file(${APPS}/${A}/${A}.${EXT} ${CMAKE_BINARY_DIR}/${A}.${EXT} COPYONLY)
    endif()
  endforeach()
endforeach()
# astro_image 额外要 image_lib（astroImage.h + TASImage 链）
target_link_libraries(astro_image PRIVATE image_lib)

# GUI 壳
# 目标名 astroroot_app：与库目标 astroROOT 只差大小写，APFS 大小写不敏感会让
# CMakeFiles/astroROOT.dir 被同名目录覆盖（实际踩过：build.make 互相覆盖合并）。
# 产物名仍是 astroroot
add_executable(astroroot_app apps/astroroot/astroroot.cxx)
set_target_properties(astroroot_app PROPERTIES OUTPUT_NAME astroroot)
target_link_libraries(astroroot_app PRIVATE astroROOT ROOT::Rint)

add_executable(param_gui apps/param_gui/param_gui_main.cpp)
target_link_libraries(param_gui PRIVATE param_gui_lib)
configure_file(${APPS}/param_gui/pg_example.par ${CMAKE_BINARY_DIR}/pg_example.par COPYONLY)

# M5 冒烟：CLI 全链路（依赖 smoke_tf 产物 tmp/smoke_tf/tf_smoke.fits）
# pil 参数用 argv 覆盖（name=value）；PFILES 指 apps/<名> 找 .par（q 参数不回写）
add_test(NAME tfdump COMMAND tfdump file=tmp/smoke_tf/tf_smoke.fits
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(tfdump PROPERTIES ENVIRONMENT "PFILES=${CMAKE_SOURCE_DIR}/apps/tfdump"
                                        DEPENDS smoke_tf)
add_test(NAME tf2tree COMMAND tf2tree inFile=tmp/smoke_tf/tf_smoke.fits
         outFile=tmp/smoke_tf/tf_smoke_tree.root
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(tf2tree PROPERTIES ENVIRONMENT "PFILES=${CMAKE_SOURCE_DIR}/apps/tf2tree"
                                        DEPENDS smoke_tf)
# tree2tf 的 all_data 是 q 参数（tree2tf.par），要吃一个换行取默认——同 smoke_pil 包 sh
add_test(NAME tree2tf
         COMMAND /bin/sh -c "printf '\\n' | \"$<TARGET_FILE:tree2tf>\" inFile=tmp/smoke_tf/tf_smoke_tree.root outFile=tmp/smoke_tf/tf_smoke_back.fits"
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(tree2tf PROPERTIES ENVIRONMENT "PFILES=${CMAKE_SOURCE_DIR}/apps/tree2tf"
                                        DEPENDS tf2tree)
# tfconvert.par 的 name/cycle/group/sameDir/compLevel/logLevel 全是 q 参数：CLI 没给就
# 提示 stdin。裸跑 EOF 报 -3004 但进程退出 0（上游不传播错误码）→ 之前 ctest 是假阳性、
# 从没写出过 .asro。喂 6 个换行取默认（同 smoke_pil/tree2tf 包 sh）。
# 输出 .asro 已存在时上游会死旋（复现过，不改上游算法）→ 先 rm 再跑。
add_test(NAME tfconvert
         COMMAND /bin/sh -c "rm -f tmp/smoke_tf/convert/tf_smoke.asro && printf '\\n\\n\\n\\n\\n\\n' | \"$<TARGET_FILE:tfconvert>\" file=tmp/smoke_tf/tf_smoke.fits outFileType=asro outDir=tmp/smoke_tf/convert"
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(tfconvert PROPERTIES ENVIRONMENT "PFILES=${CMAKE_SOURCE_DIR}/apps/tfconvert"
                                        PASS_REGULAR_EXPRESSION "converted .* data structures"
                                        DEPENDS smoke_tf)

# ----------------------------------------------------------------------------
# 安装（cx 风格）：bin/lib 分离在这一步发生，装到 ~/software/install/
#   cmake --install tmp/build
# 冒烟程序是 tests，不安装；真正的产品可执行在 M5 apps 加入后补 install(TARGETS)
# ----------------------------------------------------------------------------
set(CMAKE_INSTALL_PREFIX $ENV{HOME}/software/install/)
# set(CMAKE_INSTALL_RPATH $ENV{HOME}/software/install/lib)  # 移到文件顶部全局区了：
# 此变量在 add_executable 时被读走，放这里（目标已创建）太晚，留档。
# 只装动态库（astroROOT 名字唯一不撞）；静态库 .a 不装——运行期不需要（已链进
# 可执行），且 libpil.a 这类通用名在共享 install/lib 里易撞（用户 2026-12-20）。
# 别处要静态链接时从源码树 tmp/build 取
install(TARGETS astroROOT LIBRARY DESTINATION lib/)
file(GLOB TF_HEADERS ${TF_CONTAINER}/*.h)
# TF 头照装（配装出去的 dylib+pcm/rootmap，外部工程链动态库时需要——唯一有库背书的头）
install(FILES ${TF_HEADERS} DESTINATION include/astro_root6lite)
# pil 头不装（用户 2026-12-20）：.a 不装 → 头成了陷阱；pil.h 超通用名（HEASOFT 另有一套
# 不同 API 的 pil.h），双 include 路径并存时撞。留档：
# install(FILES pil/pil.h pil/pil_error.h DESTINATION include/pil)
# 字典产物（rootmap 在构建目录 rootmap 搜索路径下必须与库同目录——lib/）
install(FILES
    ${CMAKE_BINARY_DIR}/libastroROOT_TFdict_rdict.pcm
    ${CMAKE_BINARY_DIR}/libastroROOT_TFcoldict_rdict.pcm
    ${CMAKE_BINARY_DIR}/libastroROOT_TFimgdict_rdict.pcm
    ${CMAKE_BINARY_DIR}/libastroROOT_TFstrdict_rdict.pcm
    ${CMAKE_BINARY_DIR}/libastroROOT_TFdict.rootmap
    ${CMAKE_BINARY_DIR}/libastroROOT_TFcoldict.rootmap
    ${CMAKE_BINARY_DIR}/libastroROOT_TFimgdict.rootmap
    ${CMAKE_BINARY_DIR}/libastroROOT_TFstrdict.rootmap
    DESTINATION lib/)
# M4 image_lib：静态库不装（同上理由）；但 astro_image 装进 bin 后 cling 在可执行旁
# 找 libastroROOT_image_rdict.pcm（实测），pcm 照装（rootmap 引用的是 .a 文件名、只
# 用于自动加载，静态链接场景不需要，一并不装，留档）。
install(FILES ${CMAKE_BINARY_DIR}/libastroROOT_image_rdict.pcm DESTINATION bin/)
# 头不装（用户 2026-12-20，同 pil/param_gui 理由：.a 不装 → 头没人能链；要源码树链接
# 的工程直接 include 源码树）。留档：
# install(FILES ${IMG_HEADERS} DESTINATION include/image_lib)
# M5 apps（可执行 → bin/；astroroot_app 产物名 astroroot）
# PIL 参数文件 → share/astro_root6lite/parfiles（HEASOFT syspfiles 惯例：pil 2.2.1 的
# PIL_find_pfiles 支持 "用户区;系统区" 两段式 PFILES——分号分界、区内冒号分隔、系统区
# 只读兜底；不设 PFILES 时默认只搜 "."，无内置安装路径 → 必须靠环境变量对接）
file(GLOB PAR_FILES ${CMAKE_CURRENT_SOURCE_DIR}/apps/*/*.par)
install(FILES ${PAR_FILES} DESTINATION share/astro_root6lite/parfiles)

install(TARGETS tf2tree tree2tf tfconvert tfdump tfasro_map
                astroroot_app astro_image param_gui
        RUNTIME DESTINATION bin/)

# 模块目标按拓扑序逐个加入：
#   M3 param_gui_lib  (静态库; ROOT Gui + pil)
#   M4 image_lib      (静态库; tf_container + wcs)
#   M5 astro_lib/apps (libastro 聚合 + 8 个工具；工具的 install(TARGETS ... RUNTIME bin/) 也在此)
