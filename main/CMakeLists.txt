# See the build system documentation in IDF programming guide
# for more information about component CMakeLists.txt files.



file(GLOB_RECURSE SRC_UI ${CMAKE_SOURCE_DIR} "ui/*.c"

)


idf_component_register(
    SRCS   "main.c" "aspep.c" "disp_proc.c" "data_proc.c" ${SRC_UI}      # list the source files of this component      
    INCLUDE_DIRS   "."   "ui"   # optional, add here public include directories    
    PRIV_INCLUDE_DIRS   # optional, add here private include directories
    REQUIRES            # optional, list the public requirements (component names)
    PRIV_REQUIRES       # optional, list the private requirements
)
