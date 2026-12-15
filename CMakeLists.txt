cmake_minimum_required(VERSION 3.10) #version cmake
project(QuarkDB CXX) # project name, CXX means only c++ files

set(CMAKE_EXPORT_COMPILE_COMMANDS ON) # complier flages for neovim, ignore if you use vscode

set(CMAKE_CXX_STANDARD 17) # c++ version
set(CMAKE_CXX_STANDARD_REQUIRED ON) # include the standard c++ libiray 

# add dirictories where header files exsist here (for now no need to modify)
include_directories(
    disk_io/includes
    execution/includes
    parsing/includes
    ui/includes
    shared
)

# add code files with relative path to project root``
add_executable(app
    main.cpp
    disk_io/disk_manager.cpp
    disk_io/Page.cpp
    disk_io/file_manager.cpp
    execution/executor.cpp
    parsing/parser.cpp
    parsing/tokenizer.cpp
    ui/ui.cpp
    utils/utils.cpp
)
