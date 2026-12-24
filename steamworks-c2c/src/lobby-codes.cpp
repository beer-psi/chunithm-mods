#include "lobby-codes.h"

const char LobbyCodeCharset[] = {
    '2', '3', '4', '5', '6', '7', '9',
    'A', 'C', 'D', 'E', 'F', 'G', 'H',
    'J', 'K', 'L', 'M', 'N', 'P', 'Q',
    'R', 'S', 'T', 'U', 'V', 'W', 'X',
    'Y', 'Z'
};
const size_t LobbyCodeCharsetCount = _countof(LobbyCodeCharset);

std::string LobbyIDToCode(CSteamID id) {
    std::string result;
    result.reserve(8);

    uint32_t accountID = id.GetAccountID();

    while (accountID > 0) {
        uint32_t remainder = accountID % LobbyCodeCharsetCount;
        accountID = (accountID - remainder) / LobbyCodeCharsetCount;
        result = LobbyCodeCharset[remainder] + result;
    }

    return result;
}

CSteamID LobbyCodeToID(std::string code) {
    uint32_t accountID = 0;

    for (size_t i = 0; i < code.size(); i++) {
        for (int j = 0; j < LobbyCodeCharsetCount; j++) {
            if (code[i] == LobbyCodeCharset[j]) {
                accountID = accountID * LobbyCodeCharsetCount + j;
            }
        }
    }

    return CSteamID(accountID, 393216, k_EUniversePublic, k_EAccountTypeChat);
}
