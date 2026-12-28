// Which icon belongs to which command.
#include "sdk.h"
#include "native.h"
#include <wx/xrc/xmlres.h>
#include <unordered_map>

namespace reforged {

namespace {

const std::pair<const char*, const char*> StockIcons[] = {
    {"core/file_open", "file-open"}, {"core/file_new", "file-new"}, {"core/history_clear", "history-clear"},
    {"core/file_save", "file-save"}, {"core/file_save_as", "file-save-as"}, {"core/file_save_all", "file-save-all"},
    {"core/file_close", "file-close"}, {"core/file_print", "file-print"}, {"core/exit", "exit"},
    {"core/undo", "undo"}, {"core/redo", "redo"}, {"core/edit_cut", "cut"}, {"core/edit_copy", "copy"},
    {"core/edit_paste", "paste"}, {"core/bookmark_add", "bookmark"}, {"core/find", "find"},
    {"core/find_in_files", "find-files"}, {"core/find_next", "find-next"}, {"core/find_prev", "find-prev"},
    {"core/search_replace", "replace"}, {"core/search_replace_in_files", "replace-files"}, {"core/goto", "goto"},
    {"core/manage_plugins", "plug"}, {"core/help_info", "info"}, {"core/help_idea", "idea"},
    {"core/dbg/run", "debug"}, {"core/dbg/pause", "pause"}, {"core/dbg/stop", "stop"}, {"core/dbg/run_to", "run-to"},
    {"core/dbg/next", "step-over"}, {"core/dbg/step", "step-into"}, {"core/dbg/step_out", "step-out"},
    {"core/dbg/next_inst", "next-inst"}, {"core/dbg/step_inst", "step-inst"}, {"core/dbg/window", "windows"},
    {"core/dbg/info", "info"}, {"core/folder_open", "folder-open"}, {"core/gear", "gear"},
    {"compiler/compile", "build"}, {"compiler/run", "run"}, {"compiler/compile_run", "build-run"},
    {"compiler/rebuild", "rebuild"}, {"compiler/stop", "stop"}, {"sdk/select_target", "target"},
    {"sdk/missing_icon", "missing"}, {"incremental_search/case", "case"},
    {"incremental_search/highlight", "highlight"}, {"incremental_search/regex", "regex"},
    {"incremental_search/selected_only", "selection"},
    {"wxART_GO_UP", "chevron-up"}, {"wxART_GO_DOWN", "chevron-down"}, {"wxART_GO_BACK", "chevron-left"},
    {"wxART_GO_FORWARD", "chevron-right"}, {"wxART_FIND", "find"}, {"wxART_FOLDER", "folder"},
    {"wxART_FOLDER_OPEN", "folder-open"}, {"wxART_NORMAL_FILE", "file"}, {"wxART_COPY", "copy"},
    {"wxART_CUT", "cut"}, {"wxART_PASTE", "paste"}, {"wxART_DELETE", "close"}, {"wxART_UNDO", "undo"},
    {"wxART_REDO", "redo"}, {"wxART_NEW", "file-new"}, {"wxART_FILE_OPEN", "file-open"},
    {"wxART_FILE_SAVE", "file-save"},
};

const std::pair<const char*, const char*> CommandIcons[] = {
    {"idToolNew", "file-new"}, {"idFileNew", "file-new"}, {"idFileNewEmpty", "file-new"},
    {"idFileNewProject", "project"}, {"idFileNewFile", "file-source"}, {"idFileNewTarget", "target"},
    {"idFileOpen", "file-open"}, {"idFileSave", "file-save"}, {"idFileSaveAs", "file-save-as"},
    {"idFileSaveAll", "file-save-all"}, {"idFileSaveProject", "project"}, {"idFileSaveWorkspace", "workspace"},
    {"idFileClose", "file-close"}, {"idFilePrint", "file-print"}, {"idFileExit", "exit"},
    {"idFileOpenRecentProjectClearHistory", "history-clear"}, {"idFileOpenRecentFileClearHistory", "history-clear"},
    {"idEditClearHistory", "history-clear"}, {"idEditUndo", "undo"}, {"idEditRedo", "redo"}, {"idEditCut", "cut"},
    {"idEditCopy", "copy"}, {"idEditPaste", "paste"}, {"idEditBookmarks", "bookmark"},
    {"idEditBookmarksToggle", "bookmark"}, {"idEditSelectAll", "selection"},
    {"idSearchFind", "find"}, {"idSearchFindInFiles", "find-files"}, {"idSearchFindNext", "find-next"},
    {"idSearchFindPrevious", "find-prev"}, {"idSearchReplace", "replace"},
    {"idSearchReplaceInFiles", "replace-files"}, {"idSearchGotoLine", "goto"},
    {"idViewManager", "projects"}, {"idViewLogManager", "terminal"}, {"idViewStartPage", "home"},
    {"idViewLayouts", "windows"}, {"idViewFullScreen", "maximize"},
    {"idCompilerMenuCompile", "build"}, {"idCompilerMenuCompileFile", "build"}, {"idCompilerMenuRun", "run"},
    {"idCompilerMenuCompileAndRun", "build-run"}, {"idCompilerMenuRebuild", "rebuild"},
    {"idCompilerMenuKillProcess", "stop"}, {"idMenuSelectTargetDialog", "target"},
    {"idCompilerMenuSelectTarget", "target"},
    {"idDebuggerMenuDebug", "debug"}, {"idDebuggerMenuRunToCursor", "run-to"}, {"idDebuggerMenuNext", "step-over"},
    {"idDebuggerMenuStep", "step-into"}, {"idDebuggerMenuStepOut", "step-out"},
    {"idDebuggerMenuNextInstr", "next-inst"}, {"idDebuggerMenuStepIntoInstr", "step-inst"},
    {"idDebuggerMenuBreak", "pause"}, {"idDebuggerMenuStop", "stop"}, {"idDebuggerToolbarStop", "stop"},
    {"idDebuggerToolWindows", "windows"}, {"idDebuggingWindows", "windows"}, {"idDebuggerToolInfo", "info"},
    {"idDebuggerInfo", "info"}, {"idPluginsManagePlugins", "plug"}, {"idSettingsEnvironment", "gear"},
    {"idSettingsEditor", "edit"}, {"idSettingsCompiler", "build"}, {"idSettingsDebugger", "debug"},
    {"idHelpTips", "idea"}, {"idHelpPlugins", "plug"},
};

} // namespace

std::string IconForStockId(const std::string& stockId)
{
    for (const auto& entry : StockIcons)
        if (stockId == entry.first)
            return entry.second;
    return "";
}

std::string IconForCommand(int id)
{
    static const std::unordered_map<int, std::string> icons = [] {
        std::unordered_map<int, std::string> map;
        for (const auto& entry : CommandIcons)
            map[wxXmlResource::GetXRCID(entry.first)] = entry.second;
        map[wxID_UNDO] = "undo"; map[wxID_REDO] = "redo"; map[wxID_CUT] = "cut"; map[wxID_COPY] = "copy";
        map[wxID_PASTE] = "paste"; map[wxID_ABOUT] = "info"; map[wxID_EXIT] = "exit";
        return map;
    }();
    const auto it = icons.find(id);
    return it == icons.end() ? "" : it->second;
}

} // namespace reforged
