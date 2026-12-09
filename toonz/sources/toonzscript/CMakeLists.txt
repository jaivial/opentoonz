add_executable(toonzscript
    toonzscript.cpp
)

target_link_libraries(toonzscript
    Qt5::Core
    Qt5::Gui
    Qt5::Widgets
    Qt5::Script
    toonzlib
    tnzstdfx
    sound
    image
    colorfx
    toonzqt
)
