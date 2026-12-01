cmake_minimum_required(VERSION 3.16)
project(wisdom_qt LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
find_package(Qt6 REQUIRED COMPONENTS Quick)
qt_add_executable(wisdom-qt main.cpp)
qt_add_resources(wisdom-qt "ui" PREFIX "/" FILES Main.qml
  WisdomUI/qmldir WisdomUI/Theme.qml WisdomUI/Motion.qml WisdomUI/WRow.qml WisdomUI/WPill.qml WisdomUI/WMenu.qml WisdomUI/WIconButton.qml WisdomUI/WAddressBar.qml WisdomUI/WLauncher.qml WisdomUI/WTooltip.qml WisdomUI/WToggle.qml WisdomUI/WSheet.qml WisdomUI/WDownloads.qml WisdomUI/PageContract.qml)
target_link_libraries(wisdom-qt PRIVATE Qt6::Quick)
