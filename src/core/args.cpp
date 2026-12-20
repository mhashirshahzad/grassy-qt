#include "args.hpp"
#include <cstdio>
#include <cstring>
#include "lua.hpp"

int handleArgs(int argc, char *argv[])
{
    // make sure argc is greater than 2; this function is only called when it is greater than 2
    if (std::strcmp(argv[1], "--help") == 0 || std::strcmp(argv[1], "-h") == 0)
    {
        std::fputs("grassy --- an app to manage minecraft servers (run without args for gui)\n",
                   stdout);
        std::fputs("--help    | -h               Get this printed\n", stdout);
        std::fputs("--run-lua | --lua            Run a lua script, also pass <script.lua> as 3rd arg\n", stdout);
    }
    if (std::strcmp(argv[1], "--run-lua") == 0 || std::strcmp(argv[1], "--lua") == 0)
    {
        if (argc < 3)
        {

            std::fputs("usage: grassy --run-lua <script.lua>\n", stderr);
            return 2;
        }
        return runLuaScript(argc, argv);
    }

    return 0;
}

int runLuaScript(int argc, char *argv[])
{
    lua_State *state = luaL_newstate();

    if (!state)
    {
        std::fputs("grassy: could not create Lua state\n", stderr);
        return 1;
    }

    luaL_openlibs(state);
    lua_createtable(state, argc - 3, 0);
    lua_pushstring(state, argv[2]);
    lua_rawseti(state, -2, 0);
    for (int index = 3; index < argc; ++index)
    {
        lua_pushstring(state, argv[index]);
        lua_rawseti(state, -2, index - 2);
    }
    lua_setglobal(state, "arg");

    if (luaL_loadfile(state, argv[2]) != LUA_OK || lua_pcall(state, 0, LUA_MULTRET, 0) != LUA_OK)
    {
        const char *message = lua_tostring(state, -1);
        std::fprintf(stderr, "grassy: %s\n", message ? message : "unknown Lua error");
        lua_close(state);
        return 1;
    }

    lua_close(state);
    return 0;
}
