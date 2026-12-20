include(FetchContent)

# ---------------- ImGui ----------------
FetchContent_Declare(
    imgui
    GIT_REPOSITORY "https://github.com/ocornut/imgui"
    # Must match the era of the backend copies in src/ImGui: the
    # ImGui_ImplVulkan_InitInfo layout changed in v1.92.3 and the AddPolyline
    # signature in v1.92.8 (needed by the pinned ImGuizmo commit)
    GIT_TAG v1.92.2b-docking
)

FetchContent_GetProperties(imgui)
if (NOT imgui_POPULATED)
    FetchContent_Populate(imgui)
    set(IMGUI_INCLUDE_DIR ${imgui_SOURCE_DIR}/ PARENT_SCOPE)
    file(GLOB IMGUI_SOURCES ${imgui_SOURCE_DIR}/*.cpp)
    file(GLOB IMGUI_HEADERS ${imgui_SOURCE_DIR}/*.h)
    add_library(imgui ${IMGUI_SOURCES})
endif ()

# ---------------- FileBrowser ----------------
FetchContent_Declare(
    imgui-filebrowser
    GIT_REPOSITORY https://github.com/AirGuanZ/imgui-filebrowser
    GIT_TAG origin/master
)

FetchContent_MakeAvailable(imgui-filebrowser)

set(imgui-filebrowser ${imgui-filebrowser_SOURCE_DIR} PARENT_SCOPE)
set(imgui_SOURCE_DIR ${imgui_SOURCE_DIR} PARENT_SCOPE)

# ---------------- ImGuizmo ----------------
FetchContent_Declare(
    imguizmo
    GIT_REPOSITORY "https://github.com/CedricGuillemet/imguizmo"
    # Last commit before the upstream repo restructuring (sources moved to src/)
    GIT_TAG 9fb663e11306b089d5115591d6ea52fae7ef19e9
)

FetchContent_GetProperties(imguizmo)
if (NOT imguizmo_POPULATED)
    FetchContent_Populate(imguizmo)

    # ImGuizmo.h uses ImGui types without including imgui.h; prepend the include once
    file(READ "${imguizmo_SOURCE_DIR}/ImGuizmo.h" ORIGINAL_CONTENT)
    if (NOT ORIGINAL_CONTENT MATCHES "^#include <imgui\\.h>")
        file(WRITE "${imguizmo_SOURCE_DIR}/ImGuizmo.h" "#include <imgui.h>\n${ORIGINAL_CONTENT}")
    endif ()

    set(IMGUIZMO_INCLUDE_DIR ${imguizmo_SOURCE_DIR}/ PARENT_SCOPE)
    file(GLOB IMGUIZMO_SOURCES ${imguizmo_SOURCE_DIR}/*.cpp)
    file(GLOB IMGUIZMO_HEADERS ${imguizmo_SOURCE_DIR}/*.h)
    add_library(imguizmo ${IMGUIZMO_SOURCES})

    target_include_directories(imguizmo PUBLIC 
        ${imguizmo_SOURCE_DIR}
        ${imgui_SOURCE_DIR}
    )

    target_link_libraries(imguizmo PUBLIC imgui)
endif ()

set(imguizmo_INCLUDE_DIR ${imguizmo_SOURCE_DIR} PARENT_SCOPE)

# ---------------- meshoptimizer ----------------
# Import-time mesh processing: LOD chain simplification (and, next phase,
# meshlet building for the clustered mesh-shader path). Pinned like every
# other FetchContent dep.
FetchContent_Declare(
    meshoptimizer
    GIT_REPOSITORY "https://github.com/zeux/meshoptimizer"
    GIT_TAG v0.22
)
set(MESHOPT_BUILD_DEMO OFF CACHE BOOL "" FORCE)
set(MESHOPT_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
set(MESHOPT_BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(meshoptimizer)
