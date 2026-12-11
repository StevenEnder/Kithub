# SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
# SPDX-License-Identifier: GPL-3.0-or-later
#
# KDE 应用（C++ / Qt Widgets + KXmlGui）构建脚本
# 细节：见 skill 的 references/cmake-kf6.md

cmake_minimum_required(VERSION 3.20)

project(kithub VERSION 1.2.0 LANGUAGES CXX)

set(QT_MIN_VERSION "6.7.0")
set(KF_MIN_VERSION "6.0.0")

# ---- KDE 基础：ECM 必须先于任何 KDE 宏 --------------------------------
find_package(ECM ${KF_MIN_VERSION} REQUIRED NO_MODULE)
set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH})

include(ECMSetupVersion)          # ecm_setup_version()
include(ECMQtDeclareLoggingCategory)  # ecm_qt_declare_logging_category()
include(KDEInstallDirs6)          # KDE_INSTALL_APPDIR / METAINFODIR / ...
include(KDECMakeSettings)         # AUTOMOC、build type、RPATH
include(FeatureSummary)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Core Gui Widgets Network)
# KTextEditor: 文件编辑器用 Kate 引擎（多语言语法高亮、行号、折叠、括号匹配）
find_package(KF6Notifications REQUIRED)
find_package(KF6TextEditor REQUIRED)
find_package(KF6SyntaxHighlighting REQUIRED)
find_package(KF6Parts REQUIRED)

find_package(KF6 ${KF_MIN_VERSION} REQUIRED COMPONENTS
    CoreAddons
    Config
    ConfigWidgets
    I18n
    XmlGui
    WidgetsAddons
)

# kconfig_add_kcfg_files() 的宏文件（KF6ConfigMacros）不在 CMake 默认搜索路径里，
# 必须把 KF6Config 的 cmake 目录加进来，否则 include(KF6ConfigMacros) 失败
list(APPEND CMAKE_MODULE_PATH ${KF6Config_DIR})

# 生成 <slug>_version.h：源码里 #include "<slug>_version.h"
ecm_setup_version(${PROJECT_VERSION}
    VARIABLE_PREFIX KITHUB
    VERSION_HEADER "${CMAKE_CURRENT_BINARY_DIR}/kithub_version.h"
    SOVERSION 1
)

add_subdirectory(src)

# ---- 翻译 -------------------------------------------------------------
# 源码字符串是中文（原文），en.po 提供中文→英文翻译。
# KI18n 把 en / en_US 视为源语言而跳过加载，所以同时装到 en_GB 等变体，
# 用户用 `LANGUAGE=en_GB kithub` 即可得到英文界面。
find_program(MSGFMT_EXECUTABLE msgfmt)
if(MSGFMT_EXECUTABLE)
    file(GLOB PO_FILES "${CMAKE_CURRENT_SOURCE_DIR}/po/*.po")
    foreach(PO_FILE ${PO_FILES})
        get_filename_component(LANG "${PO_FILE}" NAME_WE)
        # 主语言目录（en）——KI18n 在 en 下会用原文，这里仍装上以备用
        install(CODE "
            execute_process(COMMAND ${CMAKE_COMMAND} -E make_directory
                \"$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/share/locale/${LANG}/LC_MESSAGES\")
            execute_process(COMMAND ${MSGFMT_EXECUTABLE} -o
                \"$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/share/locale/${LANG}/LC_MESSAGES/kithub.mo\"
                \"${PO_FILE}\")
        ")
        # en_GB 变体：KI18n 会真正加载非源语言目录；
        # zh_CN 等中文变体不装翻译——源码原文就是中文，直接显示即可。
        foreach(VARIANT en_GB)
            install(CODE "
                execute_process(COMMAND ${CMAKE_COMMAND} -E make_directory
                    \"$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/share/locale/${VARIANT}/LC_MESSAGES\")
                execute_process(COMMAND ${MSGFMT_EXECUTABLE} -o
                    \"$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/share/locale/${VARIANT}/LC_MESSAGES/kithub.mo\"
                    \"${PO_FILE}\")
            ")
        endforeach()
    endforeach()
endif()

# ---- 桌面集成文件 ------------------------------------------------------
# 生成期替换 Exec/TryExec 为安装前缀下的绝对路径：
# 桌面会话的 PATH 不一定含 ~/.local/bin（Plasma 6 由 systemd 启动，不读 ~/.profile），
# 靠 PATH 解析 Exec 时找不到程序，整条菜单项会被 KService 判定无效而隐藏。
configure_file(data/io.github.kithub.desktop
               ${CMAKE_CURRENT_BINARY_DIR}/io.github.kithub.desktop @ONLY)

install(FILES ${CMAKE_CURRENT_BINARY_DIR}/io.github.kithub.desktop
        DESTINATION ${KDE_INSTALL_APPDIR})
install(FILES data/io.github.kithub.metainfo.xml DESTINATION ${KDE_INSTALL_METAINFODIR})
install(FILES README.md README.en.md LICENSE DESTINATION ${KDE_INSTALL_DATADIR}/doc/kithub)
install(FILES data/icons/scalable/apps/io.github.kithub.svg
    DESTINATION ${KDE_INSTALL_ICONDIR}/hicolor/scalable/apps)
# KXmlGui 的 .rc 在 KF6 里从 share/kxmlgui5/<应用名>/ 找（KF5 时代是 share/<应用名>/）
install(FILES src/kithubui.rc src/detailui.rc src/localrepoui.rc
        src/conflictui.rc src/historyui.rc src/githubcommitsui.rc src/fileeditui.rc src/codebrowserui.rc src/releaseui.rc src/welcomeui.rc src/profileui.rc src/discussionui.rc src/settingsui.rc src/searchui.rc
        DESTINATION ${KDE_INSTALL_DATADIR}/kxmlgui5/kithub)

# 早先版本装过 pullrequestui.rc，这里清理掉，免得 kxmlgui5 目录里留孤儿文件
install(CODE "file(REMOVE \"$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/share/kxmlgui5/kithub/pullrequestui.rc\")")

feature_summary(WHAT ALL FATAL_ON_MISSING_REQUIRED_PACKAGES)
