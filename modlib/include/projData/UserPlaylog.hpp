#pragma once

#include <cstddef>
#include <cstdint>

#include "msvc/std/string.hpp"

namespace projData {

struct UserPlaylog {
    int32_t placeId;
    int32_t userPlayDate;
    int32_t playDate;
    uint8_t track;
    uint8_t _padding0[3];
    int32_t musicId;
    uint8_t level;
    uint8_t customId;
    uint8_t _padding1[2];
    uint16_t playKind;
    uint8_t _padding2[2];
    uint32_t opponents[3];
    int32_t score;
    uint16_t rank;
    uint8_t _padding3[2];
    int32_t maxCombo;
    int32_t maxChain;
    int32_t judgeGuilty;
    int32_t judgeAttack;
    int32_t judgeJustice;
    int32_t judgeCritical;
    int32_t judgeHeaven;
    int32_t rateTap;
    int32_t rateHold;
    int32_t rateSlide;
    int32_t rateAir;
    int32_t rateFlick;
    bool isNewRecord;
    bool isClear;
    bool isFullCombo;
    uint8_t _padding4;
    uint16_t fullChainKind;
    uint8_t _padding5[2];
    bool isAllJustice;
    bool isContinue;
    bool isFreeToPlay;
    uint8_t _padding6;
    int32_t playerRating;
    int32_t characterId;
    int32_t charaIllustId;
    int32_t skillId;
    int32_t skillLevel;
    int32_t skillEffect;
    int32_t eventId;
    msvc::std::string extStr[2];
    int32_t ext[3];
    int32_t monthPoint;
    int32_t eventPoint;
    int32_t commonId;
    int32_t ticketId;
};

static_assert(offsetof(UserPlaylog, score) == 0x28);
static_assert(sizeof(UserPlaylog) == 0xD4);

}; // namespace projData
