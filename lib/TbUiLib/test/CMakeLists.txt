add_executable(TbUiLibTest)
EMBED_UTF8_MANIFEST(TbUiLibTest)
# Validate the actual shipped Source profiles, not a duplicated JSON test string.
set_source_files_properties(
  src/tst_SourceMaterialBrowser.cpp
  src/tst_SourcePaintedEditing.cpp
  PROPERTIES
    COMPILE_DEFINITIONS "TB_SOURCE_PROFILE_DIR=\"${CMAKE_SOURCE_DIR}/app/TrenchBroom/resources/games\"")

target_sources(TbUiLibTest
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/RunAllTests.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_ActionContext.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_ActionInfo.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_Actions.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_CompilationDialog.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_CompilationProfileManager.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_CompilationRunner.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_CompilationTaskListBox.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_InfoPanel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_ViewEditor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_EntityDefinitionFileChooser.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_EntityMaterialPicker.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_EntityPropertyGrid.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_EntityPropertyModel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_EntityReport.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_SourceEntityInspector.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_SourceWorldEditor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_SourceCompatibility.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_SourceSurfPresets.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_InputEvent.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_EntityBrowser.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_FileLogger.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_ImageListBox.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_LaunchGameEngine.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_LaunchGameEngineDialog.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_MapWindow.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_MaterialBrowserListing.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_MaterialBrowserOrder.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_MaterialCollectionEditor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_NativeCordonEditor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_NativeVisgroupEditor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_MultiCompletionLineEdit.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_QMenuUtils.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_QPathUtils.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_QPreferenceStore.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_QPreferenceStoreUtils.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_QStringUtils.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_QVecUtils.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_RecentDocuments.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_KeyboardShortcutUtils.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_LayerListBox.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_SourceBuild.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_SourceBuildSetup.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_SourceToolInstaller.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_SourceLoadProgress.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_SourcePaintedEditing.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_SourceToolsDialog.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_SliderField.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_SourceAssetPicker.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_SourceMaterialBrowser.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_SourceDisplacementBrush.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_SourceLightmapControls.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_SourceEntityDirectionControls.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_SurfRampDialog.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_SourcePropBrowser.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_SourcePropModelList.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_SourcePropCatalogueTask.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_SourceMaterialCatalogueTask.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_SourceMaterialCatalogueBrowser.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_SourcePropCatalogueBrowser.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_SourcePropFolderList.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_RenderView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_SmartChoiceEditor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_ScaleToolPage.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_SystemPaths.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_TextOutputAdapter.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_UpdateVersion.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tst_WidgetShowObserver.cpp

  PUBLIC FILE_SET cmd_tool TYPE HEADERS
    BASE_DIRS ${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>
)

add_compile_definitions(CATCH_CONFIG_ENABLE_ALL_STRINGMAKERS=1)

target_link_libraries(TbUiLibTest PRIVATE 
  CompilerConfig
  PrecompileQtHeaders
  PrecompileStdHeaders
  Catch2::Catch2WithMain
  miniz
  Qt6::Network
  Qt6::OpenGL
  Qt6::OpenGLWidgets
  Qt6::Svg
  Qt6::Test
  Qt6::Widgets
  TbAppTestUtilsLib
  TbBaseTestUtilsLib
  TbElLib
  TbElTestUtilsLib
  TbFsTestUtilsLib
  TbMdlTestUtilsLib
  TbPreferencesLib
  TbRenderLib
  TbUiLib
  TbUiTestUtilsLib
  UpdateLib
)

set_target_properties(TbUiLibTest PROPERTIES AUTOMOC TRUE)

add_dependencies(TbUiLibTest CmdTool)
file(GENERATE
  OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/CmdTool.h"
  CONTENT "#define CMD_TOOL_PATH \"$<TARGET_FILE:CmdTool>\"")

# Copy fixtures
set(TEST_FIXTURE_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/fixture)
set(TEST_FIXTURE_DEST_DIR $<TARGET_FILE_DIR:TbUiLibTest>/fixture)

add_custom_command(TARGET TbUiLibTest POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E rm -rf "${TEST_FIXTURE_DEST_DIR}"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${TEST_FIXTURE_SOURCE_DIR}" "${TEST_FIXTURE_DEST_DIR}/test"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${TB_RESOURCE_DIR}/games" "${TEST_FIXTURE_DEST_DIR}/games"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${TB_RESOURCE_DIR}/games-testing" "${TEST_FIXTURE_DEST_DIR}/games"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${TB_RESOURCE_DIR}/graphics/images" "$<TARGET_FILE_DIR:TbUiLibTest>/images"
  # Hidden MapWindow layout tests can still initialize a real OpenGL context.
  # Resolve its shaders/fonts locally, never from an owner's installed resources.
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${TB_RESOURCE_DIR}/shader" "$<TARGET_FILE_DIR:TbUiLibTest>/shader"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${TB_RESOURCE_DIR}/fonts" "$<TARGET_FILE_DIR:TbUiLibTest>/fonts"
)

include(Catch)
if(TB_SERIALIZE_UI_TESTS)
  # The tests show real windows, which can take the focus from each other when ctest
  # runs them in parallel. This keeps them from running at the same time as each other,
  # while other tests still run alongside them.
  catch_discover_tests(TbUiLibTest PROPERTIES RESOURCE_LOCK gui)
else()
  catch_discover_tests(TbUiLibTest)
endif()

add_executable(SourceBuildTestTool src/SourceBuildTestTool.cpp)
target_link_libraries(SourceBuildTestTool PRIVATE CompilerConfig Qt6::Core)
EMBED_UTF8_MANIFEST(SourceBuildTestTool)
add_dependencies(TbUiLibTest SourceBuildTestTool)
file(GENERATE
  OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/SourceBuildTestTool.h"
  CONTENT "#define SOURCE_BUILD_TEST_TOOL_PATH \"$<TARGET_FILE:SourceBuildTestTool>\"")
