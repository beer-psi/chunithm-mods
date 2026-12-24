#include <string>

#include <steam/steam_api.h>

extern const char LobbyCodeCharset[];
extern const size_t LobbyCodeCharsetCount;
std::string LobbyIDToCode(CSteamID id);
CSteamID LobbyCodeToID(std::string code);
