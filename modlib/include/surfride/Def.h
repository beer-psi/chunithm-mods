#include <cstdint>
#include <vector>  // IWYU pragma: keep

namespace surfride {
namespace header {

constexpr int32_t sr_sol_ofs = 0x40000000;
constexpr int32_t sr_scn_ofs = 0x1000000;
constexpr int32_t sr_lyr_ofs = 0x10000;
constexpr int32_t sr_anm_ofs = 0x400;
constexpr int32_t sr_cst_ofs = 1;
constexpr int32_t sr_set_ofs = 1;

class SrPlayer;
class SrVariant;
class SrSlotDataBase;

}; // namespace surfride::header
}; // namespace surfride
