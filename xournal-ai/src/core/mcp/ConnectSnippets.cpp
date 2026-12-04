#include "ConnectSnippets.h"

#include <glib.h>

#include "util/PathUtil.h"  // for getExeFile

#include "Json.h"  // for json


namespace xoj::mcp {

namespace {
/// Quoted for a POSIX shell only when it has to be
std::string shellArg(const std::string& s) {
    for (char c: s) {
        if (!g_ascii_isalnum(c) && std::string("_-./:=@%+,").find(c) == std::string::npos) {
            gchar* q = g_shell_quote(s.c_str());
            std::string r(q);
            g_free(q);
            return r;
        }
    }
    return s;
}
}  // namespace

std::string runningExecutable() {
    const auto path = Util::getExeFile().u8string();
    return std::string(reinterpret_cast<const char*>(path.data()), path.size());
}

std::vector<ConnectSnippet> connectSnippets(const std::string& url, const std::string& token, const std::string& exe) {
    const std::string bearer = "Bearer " + token;
    const std::string header = "Authorization: " + bearer;
    const std::string e = shellArg(exe);
    using ojson = nlohmann::ordered_json;  // (keys in the order people write them)
    const ojson stdioJson = {{"mcpServers", {{"xournalai", {{"command", exe}, {"args", {"--mcp-stdio"}}}}}}};
    const ojson httpJson = {
            {"mcpServers",
             {{"xournalai", {{"type", "http"}, {"url", url}, {"headers", {{"Authorization", bearer}}}}}}}};
    const ojson opencodeJson = {
            {"mcp", {{"xournalai", {{"type", "local"}, {"command", {exe, "--mcp-stdio"}}, {"enabled", true}}}}}};
    // Current Antigravity CLI Streamable HTTP schema; the old Gemini CLI individual OAuth path was retired.
    const ojson antigravityJson = {
            {"mcpServers",
             {{"xournalai", {{"serverUrl", url}, {"headers", {{"Authorization", bearer}}}}}}}};
    const std::string canvasWatchPrompt =
            "You are the live drawing assistant for xournalai. Use only the xournalai MCP tools to inspect and edit "
            "the open notebook. First call changes_get(since=0, max=5000) and remember its cursor. Then keep "
            "watching by calling wait_for_user(since=<cursor>, idle_ms=1000, timeout_s=120, render=true); after "
            "each result, update the cursor and continue the loop. When an event has type=\"intent\", treat its "
            "step/description as the user's explicit AI toolbar request and carry it out on the indicated page and "
            "region. For ordinary user ink, only improve it when Auto-improve is enabled or the user explicitly "
            "asks. Inspect the relevant region first, preserve unrelated ink and layout, and make edits as native "
            "editable strokes/elements using the xournalai transaction tools. Never replace a whole page unless "
            "asked. Do not access browser cookies, credentials, unrelated files, or use shell commands. If a tool "
            "requires permission, ask the user; never bypass permissions. After each task, return to wait_for_user.";
    return {
            {"universal-stdio", "Any MCP client: JSON, stdio (recommended)",
             "Paste into the client's MCP configuration (its mcpServers section). The bridge reads the token itself "
             "and connects whenever xournalai is running.",
             stdioJson.dump(2)},
            {"universal-http", "Any MCP client: JSON, HTTP",
             "Paste into the client's MCP configuration (Antigravity CLI, Cursor, VS Code, …). Works while xournalai "
             "is running; the token is in it.",
             httpJson.dump(2)},
            {"url", "URL and header",
             "For anything else: MCP Streamable HTTP at this URL, with this header on every request.",
             "URL:    " + url + "\nHeader: " + header},
            {"claude-stdio", "Claude Code (Claude account, no API key)",
             "Run once in a terminal. Sign in inside the official Claude Code CLI with your own Claude account; the CLI "
             "keeps its credentials. xournalai is then available in your Claude Code projects.",
             "claude mcp add -s user xournalai -- " + e + " --mcp-stdio"},
            {"claude-http", "Claude Code (HTTP)", "Run once in a terminal.",
             "claude mcp add -s user --transport http xournalai " + url + " --header \"" + header + "\""},
            {"codex", "OpenAI Codex (ChatGPT Free account supported)",
             "Run once in a terminal. Sign in with your ChatGPT account in the official Codex CLI; Free-plan usage "
             "limits apply. It goes to ~/.codex/config.toml.",
             "codex mcp add xournalai -- " + e + " --mcp-stdio"},
            {"antigravity", "Google Antigravity CLI (free Google account)",
             "Install the official Antigravity CLI and run agy once. Sign in with your Google account in the browser "
             "(Firefox if it is your default browser), then merge this entry into mcpServers in "
             "~/.gemini/config/mcp_config.json. This is the supported individual/free replacement for Gemini CLI.",
             antigravityJson.dump(2)},
            {"gemini", "Gemini CLI (enterprise Code Assist only)",
             "For Gemini Code Assist Standard/Enterprise organizations only. Individual/free Google accounts moved "
             "to Antigravity CLI on 18 June 2026.",
             "gemini mcp add -s user xournalai " + e + " --mcp-stdio"},
            {"opencode", "OpenCode", "Merge into opencode.json (the project's or ~/.config/opencode/opencode.json).",
             opencodeJson.dump(2)},
            {"canvas-watch", "Canvas assistant prompt (keep watching)",
             "After configuring and signing in to a provider, paste this prompt into its chat to keep the session "
             "watching for AI toolbar requests and user drawing through MCP.",
             canvasWatchPrompt},
    };
}

}  // namespace xoj::mcp
