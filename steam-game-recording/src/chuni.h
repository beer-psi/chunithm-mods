#include <cstdint>
#include <span>

#include "projData/MusicData.hpp"

namespace chuni {

inline uintptr_t addr_UserDataManager = 0;
inline ptrdiff_t off_UserDataManager_Impl_PlayRecords = 0;

// UserDataManager::Impl+0x1400 on X-VERSE-X, this contains
// the music ID and some other stuff, usually passed into functions
// to get music data. Tentative name.
inline void* (__fastcall *UserDataManager_GetMusicKey)(void* self) = nullptr;
inline projData::MusicData* (__fastcall *GetMusicDataByKey)(void* key) = nullptr;

inline uintptr_t hook_PlayMusic_State_Load_initFunc_addr = 0;
inline uintptr_t hook_PlayMusicResultAllObject_State_2_initFunc_addr = 0;
inline uintptr_t hook_Play_State_PlayMusicResult_updateFunc_addr = 0;

bool init(const std::span<const char> region);
};
