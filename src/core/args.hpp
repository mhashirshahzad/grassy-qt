#pragma once

// only call this function if argc is > 2;
int handleArgs(int argc, char *argv[]);
// runs a passed script using built-in lua
int runLuaScript(int argc, char *argv[]);
