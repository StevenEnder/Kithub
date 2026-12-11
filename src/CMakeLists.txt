# SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
# SPDX-License-Identifier: GPL-3.0-or-later

include(KF6ConfigMacros)   # kconfig_add_kcfg_files()

set(KITHUB_SOURCES
    main.cpp
    mainwindow.cpp
    mainwindow.h
    githubclient.cpp
    githubclient.h
    tokenstore.cpp
    tokenstore.h
    diffview.cpp
    diffview.h
    diffgutter.cpp
    diffgutter.h
    graphmodel.cpp
    graphmodel.h
    graphdelegate.cpp
    graphdelegate.h
    codebrowserwindow.cpp
    codebrowserwindow.h
    releasewindow.cpp
    releasewindow.h
    welcomewindow.cpp
    welcomewindow.h
    profilewindow.cpp
    profilewindow.h
    discussionwindow.cpp
    discussionwindow.h
    settingswindow.cpp
    settingswindow.h
    searchwindow.cpp
    searchwindow.h
    repoworkspace.cpp
    repoworkspace.h
    notificationhelper.cpp
    notificationhelper.h
    oauthflow.cpp
    oauthflow.h
    pullrequestwindow.cpp
    pullrequestwindow.h
    issuewindow.cpp
    issuewindow.h
    gitrunner.cpp
    gitrunner.h
    localrepowindow.cpp
    localrepowindow.h
    conflictparser.cpp
    conflictparser.h
    mergeconflictwindow.cpp
    mergeconflictwindow.h
    historywindow.cpp
    historywindow.h
    languagebar.cpp
    languagebar.h
    repoeditdialog.cpp
    repoeditdialog.h
    fileeditdialog.cpp
    fileeditdialog.h
    githubcommitswindow.cpp
    githubcommitswindow.h
    commentthread.cpp
    commentthread.h
    commentcomposedialog.cpp
    commentcomposedialog.h
    appconfig.kcfgc
)

# KConfig XT -> appconfig.h（存上次仓库）
kconfig_add_kcfg_files(KITHUB_SOURCES appconfig.kcfgc)

add_executable(kithub ${KITHUB_SOURCES})

target_link_libraries(kithub PRIVATE
    Qt6::Widgets
    Qt6::Network
    KF6::CoreAddons
    KF6::ConfigCore
    KF6::ConfigGui
    KF6::ConfigWidgets
    KF6::I18n
    KF6::XmlGui
    KF6::WidgetsAddons
    KF6::Notifications
    KF6::TextEditor
    KF6::SyntaxHighlighting
    KF6::Parts
)

target_include_directories(kithub PRIVATE
    ${CMAKE_BINARY_DIR}
    ${CMAKE_CURRENT_BINARY_DIR}
)

target_compile_definitions(kithub PRIVATE
    TRANSLATION_DOMAIN="kithub"
)

install(TARGETS kithub ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})

# 开发期资源同步：没安装也能跑出正确菜单/图标
add_custom_command(TARGET kithub POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/kithubui.rc
        ${CMAKE_BINARY_DIR}/share/kxmlgui5/kithub/kithubui.rc
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/detailui.rc
        ${CMAKE_BINARY_DIR}/share/kxmlgui5/kithub/detailui.rc
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/localrepoui.rc
        ${CMAKE_BINARY_DIR}/share/kxmlgui5/kithub/localrepoui.rc
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/conflictui.rc
        ${CMAKE_BINARY_DIR}/share/kxmlgui5/kithub/conflictui.rc
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/historyui.rc
        ${CMAKE_BINARY_DIR}/share/kxmlgui5/kithub/historyui.rc
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/githubcommitsui.rc
        ${CMAKE_BINARY_DIR}/share/kxmlgui5/kithub/githubcommitsui.rc
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/fileeditui.rc
        ${CMAKE_BINARY_DIR}/share/kxmlgui5/kithub/fileeditui.rc
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/codebrowserui.rc
        ${CMAKE_BINARY_DIR}/share/kxmlgui5/kithub/codebrowserui.rc
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/releaseui.rc
        ${CMAKE_BINARY_DIR}/share/kxmlgui5/kithub/releaseui.rc
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/welcomeui.rc
        ${CMAKE_BINARY_DIR}/share/kxmlgui5/kithub/welcomeui.rc
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/profileui.rc
        ${CMAKE_BINARY_DIR}/share/kxmlgui5/kithub/profileui.rc
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/discussionui.rc
        ${CMAKE_BINARY_DIR}/share/kxmlgui5/kithub/discussionui.rc
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/settingsui.rc
        ${CMAKE_BINARY_DIR}/share/kxmlgui5/kithub/settingsui.rc
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/searchui.rc
        ${CMAKE_BINARY_DIR}/share/kxmlgui5/kithub/searchui.rc
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_BINARY_DIR}/io.github.kithub.desktop
        ${CMAKE_BINARY_DIR}/share/applications/io.github.kithub.desktop
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/../data/icons/scalable/apps/io.github.kithub.svg
        ${CMAKE_BINARY_DIR}/share/icons/hicolor/scalable/apps/io.github.kithub.svg
    COMMENT "同步 .rc / desktop / 图标到 build/share"
)
