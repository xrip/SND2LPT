/*
 * 24-voice General MIDI sine + drum synthesizer at 24 kHz for PY32F003 (Cortex-M0+).
 * Adapted from the bank-free sine backend in xrip's midi emulator.
 */

#include <stddef.h>
#include "midi_synth.h"

extern void *memset(void *dst, int c, size_t n);

#define DRUM_BODY_GAIN   96u
#define DRUM_PUNCH_GAIN  64u
#define DRUM_INC_SNARE   32212255u
#define DRUM_INC_RIDE    89478485u
#define DRUM_INC_COWBELL 143165577u
#define MIDI_NOISE_INIT  0x7EC80000u

enum {
    DRUM_T_KICK = 0,
    DRUM_T_SNARE,
    DRUM_T_STICK,
    DRUM_T_CLAP,
    DRUM_T_TOM,
    DRUM_T_HIHAT_C,
    DRUM_T_HIHAT_O,
    DRUM_T_CRASH,
    DRUM_T_RIDE,
    DRUM_T_COWBELL,
    DRUM_T_GENERIC
};

/* GM percussion map for MIDI notes 35..81. */
static const uint8_t k_drum_type_map[47] = {
    DRUM_T_KICK, DRUM_T_KICK, DRUM_T_STICK, DRUM_T_SNARE, DRUM_T_CLAP,
    DRUM_T_SNARE, DRUM_T_TOM, DRUM_T_HIHAT_C, DRUM_T_TOM, DRUM_T_HIHAT_C,
    DRUM_T_TOM, DRUM_T_HIHAT_O, DRUM_T_TOM, DRUM_T_TOM, DRUM_T_CRASH,
    DRUM_T_TOM, DRUM_T_RIDE, DRUM_T_CRASH, DRUM_T_RIDE, DRUM_T_GENERIC,
    DRUM_T_CRASH, DRUM_T_COWBELL, DRUM_T_CRASH, DRUM_T_GENERIC, DRUM_T_RIDE,
    DRUM_T_TOM, DRUM_T_TOM, DRUM_T_GENERIC, DRUM_T_GENERIC, DRUM_T_TOM,
    DRUM_T_GENERIC, DRUM_T_GENERIC, DRUM_T_COWBELL, DRUM_T_COWBELL, DRUM_T_GENERIC,
    DRUM_T_GENERIC, DRUM_T_GENERIC, DRUM_T_GENERIC, DRUM_T_GENERIC, DRUM_T_GENERIC,
    DRUM_T_STICK, DRUM_T_STICK, DRUM_T_STICK, DRUM_T_GENERIC, DRUM_T_GENERIC,
    DRUM_T_GENERIC, DRUM_T_GENERIC
};

static const uint8_t k_drum_decay[11] = {
    11, 10, 7, 9, 10, 8, 11, 13, 12, 9, 9
};

typedef struct {
    uint8_t attack_shift;
    uint8_t decay_shift;
    uint8_t sustain_level;
    uint8_t gain;
} gm_env_t;

static const gm_env_t k_gm_env[128] = {
    {0, 7,   0,  74}, {0, 7,   0,  79}, {0, 7,   0, 108}, {0, 7,   0, 106},
    {0, 7,   0, 114}, {0, 7, 121,  68}, {0, 7,   0,  80}, {0, 7, 111, 103},
    {0, 7,   0, 119}, {0, 7,   0, 132}, {0, 7,   0, 135}, {0, 7,   0, 117},
    {0, 7,   0, 101}, {0, 7,   0, 154}, {0, 7,   0,  67}, {0, 7,   0, 139},
    {0, 5, 196,  77}, {0, 2, 200, 161}, {0, 3, 196, 152}, {2, 4, 199,  63},
    {2, 6, 197,  84}, {0, 7, 196, 138}, {1, 7, 194,  95}, {1, 7, 196, 123},
    {0, 7,   0, 110}, {0, 7,   0, 121}, {0, 7,   0, 146}, {0, 7,   0, 113},
    {0, 7,   0, 115}, {0, 7, 194, 113}, {0, 7, 193, 114}, {0, 7,   0, 131},
    {0, 7, 150, 156}, {0, 7, 165, 130}, {0, 7, 167, 116}, {0, 7,   0, 103},
    {0, 7, 145, 158}, {0, 7, 145, 143}, {0, 7, 121, 148}, {0, 7, 157, 130},
    {1, 7, 196,  98}, {1, 7, 196, 116}, {1, 7, 196, 109}, {1, 7, 196, 111},
    {1, 7, 196,  82}, {0, 7,   0, 172}, {0, 7,   0, 183}, {0, 7,   0,  93},
    {2, 7, 196, 109}, {3, 7, 194, 110}, {2, 7, 198, 100}, {1, 7, 196,  89},
    {1, 7, 196, 158}, {0, 7, 183, 122}, {1, 7, 192, 117}, {0, 7,   0, 205},
    {0, 7, 196, 151}, {0, 7, 197, 121}, {0, 7, 194, 166}, {0, 7, 194,  94},
    {0, 7, 194, 108}, {0, 7, 194, 169}, {0, 7, 189, 109}, {0, 7, 186, 128},
    {1, 6, 196, 122}, {0, 7, 193, 157}, {0, 7, 196, 100}, {0, 7, 191, 116},
    {0, 7, 196, 148}, {0, 7, 196, 121}, {0, 7, 196, 133}, {1, 7, 194, 124},
    {0, 7, 196, 122}, {0, 7, 197, 147}, {0, 7, 194, 100}, {0, 7, 195, 133},
    {0, 7, 196, 130}, {0, 7, 196, 107}, {2, 7, 196, 159}, {0, 7, 194, 171},
    {0, 7, 194, 126}, {0, 7, 194, 174}, {0, 7, 197, 168}, {0, 7, 191, 164},
    {0, 7, 192, 132}, {0, 7, 196, 160}, {0, 7, 189, 171}, {0, 7, 192, 131},
    {0, 7, 174, 106}, {3, 2, 200,  82}, {0, 7, 188,  98}, {2, 7, 196, 164},
    {1, 7, 182, 108}, {3, 7, 125, 107}, {1, 7, 183, 149}, {3, 7, 189, 113},
    {0, 7,   0, 160}, {1, 7, 186,  77}, {0, 7,   0, 155}, {0, 7, 176, 199},
    {0, 7,   0, 162}, {3, 2, 200,  62}, {0, 7, 181, 189}, {0, 7, 196, 120},
    {0, 7,   0,  97}, {0, 7,   0, 157}, {0, 7,   0, 170}, {0, 7,   0, 137},
    {0, 7,   0, 165}, {0, 7, 196, 139}, {1, 7, 196, 112}, {1, 7, 194, 152},
    {0, 7,   0,  89}, {0, 7,   0, 205}, {0, 7,   0,  93}, {0, 7,   0, 183},
    {0, 7,   0, 154}, {0, 7,   0, 163}, {0, 7,   0, 163}, {3, 2,   0, 126},
    {0, 7,   0,  81}, {0, 7,   0,  43}, {3, 7,   0, 154}, {0, 7,   0, 115},
    {0, 2, 200,  91}, {3, 7, 200, 173}, {3, 2, 200, 205}, {0, 7,   0, 205}
};

/* Pitch bend +/-12 semitones in Q14 (16384 = unity). */
static const uint16_t k_pitch_bend_q14[25] = {
     8192u,  8679u,  9195u,  9742u, 10321u, 10935u, 11585u, 12274u, 13004u, 13777u,
    14596u, 15464u, 16384u, 17358u, 18390u, 19484u, 20643u, 21870u, 23170u, 24548u,
    26008u, 27554u, 29193u, 30929u, 32768u
};

/* Precomputed 32-bit phase increments for MIDI notes 0..127 at 24,000 Hz. */
static const uint32_t k_note_phase_inc[128] = {
       1463116u,    1550118u,    1642292u,    1739948u,    1843411u,    1953026u,    2069159u,    2192197u,
       2322552u,    2460658u,    2606977u,    2761996u,    2926232u,    3100235u,    3284585u,    3479896u,
       3686822u,    3906052u,    4138318u,    4384395u,    4645104u,    4921317u,    5213953u,    5523991u,
       5852465u,    6200470u,    6569170u,    6959793u,    7373644u,    7812103u,    8276635u,    8768789u,
       9290209u,    9842633u,   10427907u,   11047982u,   11704930u,   12400941u,   13138339u,   13919586u,
      14747287u,   15624207u,   16553270u,   17537579u,   18580418u,   19685267u,   20855814u,   22095965u,
      23409859u,   24801882u,   26276679u,   27839171u,   29494575u,   31248413u,   33106541u,   35075158u,
      37160835u,   39370534u,   41711627u,   44191930u,   46819719u,   49603764u,   52553357u,   55678342u,
      58989149u,   62496826u,   66213081u,   70150316u,   74321671u,   78741067u,   83423255u,   88383859u,
      93639437u,   99207528u,  105106715u,  111356685u,  117978298u,  124993653u,  132426162u,  140300631u,
     148643341u,  157482134u,  166846509u,  176767719u,  187278874u,  198415056u,  210213429u,  222713370u,
     235956596u,  249987305u,  264852324u,  280601263u,  297286682u,  314964268u,  333693018u,  353535438u,
     374557749u,  396830112u,  420426858u,  445426740u,  471913192u,  499974611u,  529704648u,  561202526u,
     594573365u,  629928537u,  667386037u,  707070876u,  749115498u,  793660223u,  840853716u,  890853480u,
     943826385u,  999949222u, 1059409297u, 1122405052u, 1189146729u, 1259857073u, 1334772074u, 1414141751u,
    1498230996u, 1587320447u, 1681707432u, 1781706960u, 1887652769u, 1999898444u, 2118818594u, 2244810104u
};

/* Quarter-wave Q8 sine table (peak 127 * 256 = 32512, mirrored to 4096-point period). */
static const int16_t k_sin16_q8[1024] = {
         0,     50,    100,    150,    199,    249,    299,    349,    399,    449,    499,    549,    598,    648,    698,    748,
       798,    848,    898,    947,    997,   1047,   1097,   1147,   1197,   1247,   1296,   1346,   1396,   1446,   1496,   1545,
      1595,   1645,   1695,   1745,   1795,   1844,   1894,   1944,   1994,   2043,   2093,   2143,   2193,   2242,   2292,   2342,
      2392,   2441,   2491,   2541,   2591,   2640,   2690,   2740,   2789,   2839,   2889,   2938,   2988,   3038,   3087,   3137,
      3187,   3236,   3286,   3336,   3385,   3435,   3484,   3534,   3584,   3633,   3683,   3732,   3782,   3831,   3881,   3930,
      3980,   4029,   4079,   4128,   4178,   4227,   4277,   4326,   4375,   4425,   4474,   4524,   4573,   4622,   4672,   4721,
      4771,   4820,   4869,   4918,   4968,   5017,   5066,   5116,   5165,   5214,   5263,   5312,   5362,   5411,   5460,   5509,
      5558,   5607,   5657,   5706,   5755,   5804,   5853,   5902,   5951,   6000,   6049,   6098,   6147,   6196,   6245,   6294,
      6343,   6392,   6441,   6489,   6538,   6587,   6636,   6685,   6734,   6782,   6831,   6880,   6929,   6977,   7026,   7075,
      7123,   7172,   7221,   7269,   7318,   7367,   7415,   7464,   7512,   7561,   7609,   7658,   7706,   7755,   7803,   7851,
      7900,   7948,   7996,   8045,   8093,   8141,   8190,   8238,   8286,   8334,   8383,   8431,   8479,   8527,   8575,   8623,
      8671,   8719,   8767,   8815,   8863,   8911,   8959,   9007,   9055,   9103,   9151,   9199,   9247,   9294,   9342,   9390,
      9438,   9485,   9533,   9581,   9628,   9676,   9724,   9771,   9819,   9866,   9914,   9961,  10009,  10056,  10104,  10151,
     10198,  10246,  10293,  10340,  10388,  10435,  10482,  10529,  10576,  10624,  10671,  10718,  10765,  10812,  10859,  10906,
     10953,  11000,  11047,  11094,  11141,  11187,  11234,  11281,  11328,  11375,  11421,  11468,  11515,  11561,  11608,  11654,
     11701,  11747,  11794,  11840,  11887,  11933,  11980,  12026,  12072,  12119,  12165,  12211,  12257,  12303,  12350,  12396,
     12442,  12488,  12534,  12580,  12626,  12672,  12718,  12764,  12809,  12855,  12901,  12947,  12993,  13038,  13084,  13130,
     13175,  13221,  13266,  13312,  13357,  13403,  13448,  13494,  13539,  13584,  13630,  13675,  13720,  13765,  13810,  13856,
     13901,  13946,  13991,  14036,  14081,  14126,  14171,  14215,  14260,  14305,  14350,  14395,  14439,  14484,  14529,  14573,
     14618,  14662,  14707,  14751,  14796,  14840,  14884,  14929,  14973,  15017,  15062,  15106,  15150,  15194,  15238,  15282,
     15326,  15370,  15414,  15458,  15502,  15546,  15589,  15633,  15677,  15720,  15764,  15808,  15851,  15895,  15938,  15982,
     16025,  16068,  16112,  16155,  16198,  16242,  16285,  16328,  16371,  16414,  16457,  16500,  16543,  16586,  16629,  16672,
     16715,  16757,  16800,  16843,  16885,  16928,  16970,  17013,  17055,  17098,  17140,  17183,  17225,  17267,  17309,  17352,
     17394,  17436,  17478,  17520,  17562,  17604,  17646,  17688,  17730,  17771,  17813,  17855,  17896,  17938,  17980,  18021,
     18063,  18104,  18146,  18187,  18228,  18270,  18311,  18352,  18393,  18434,  18475,  18516,  18557,  18598,  18639,  18680,
     18721,  18761,  18802,  18843,  18883,  18924,  18965,  19005,  19045,  19086,  19126,  19167,  19207,  19247,  19287,  19327,
     19367,  19407,  19447,  19487,  19527,  19567,  19607,  19647,  19686,  19726,  19766,  19805,  19845,  19884,  19924,  19963,
     20002,  20042,  20081,  20120,  20159,  20198,  20237,  20276,  20315,  20354,  20393,  20432,  20471,  20510,  20548,  20587,
     20625,  20664,  20702,  20741,  20779,  20818,  20856,  20894,  20932,  20970,  21008,  21047,  21085,  21122,  21160,  21198,
     21236,  21274,  21311,  21349,  21387,  21424,  21462,  21499,  21536,  21574,  21611,  21648,  21686,  21723,  21760,  21797,
     21834,  21871,  21908,  21944,  21981,  22018,  22055,  22091,  22128,  22164,  22201,  22237,  22273,  22310,  22346,  22382,
     22418,  22454,  22490,  22526,  22562,  22598,  22634,  22670,  22706,  22741,  22777,  22812,  22848,  22883,  22919,  22954,
     22989,  23025,  23060,  23095,  23130,  23165,  23200,  23235,  23270,  23305,  23339,  23374,  23409,  23443,  23478,  23512,
     23547,  23581,  23615,  23650,  23684,  23718,  23752,  23786,  23820,  23854,  23888,  23922,  23955,  23989,  24023,  24056,
     24090,  24123,  24157,  24190,  24223,  24257,  24290,  24323,  24356,  24389,  24422,  24455,  24488,  24520,  24553,  24586,
     24618,  24651,  24683,  24716,  24748,  24781,  24813,  24845,  24877,  24909,  24941,  24973,  25005,  25037,  25069,  25100,
     25132,  25164,  25195,  25227,  25258,  25290,  25321,  25352,  25383,  25414,  25446,  25477,  25508,  25538,  25569,  25600,
     25631,  25661,  25692,  25722,  25753,  25783,  25814,  25844,  25874,  25904,  25935,  25965,  25995,  26024,  26054,  26084,
     26114,  26144,  26173,  26203,  26232,  26262,  26291,  26320,  26350,  26379,  26408,  26437,  26466,  26495,  26524,  26553,
     26581,  26610,  26639,  26667,  26696,  26724,  26752,  26781,  26809,  26837,  26865,  26893,  26921,  26949,  26977,  27005,
     27033,  27060,  27088,  27116,  27143,  27170,  27198,  27225,  27252,  27280,  27307,  27334,  27361,  27388,  27414,  27441,
     27468,  27495,  27521,  27548,  27574,  27600,  27627,  27653,  27679,  27705,  27731,  27757,  27783,  27809,  27835,  27861,
     27886,  27912,  27938,  27963,  27989,  28014,  28039,  28064,  28089,  28115,  28140,  28165,  28189,  28214,  28239,  28264,
     28288,  28313,  28337,  28362,  28386,  28410,  28435,  28459,  28483,  28507,  28531,  28555,  28578,  28602,  28626,  28649,
     28673,  28697,  28720,  28743,  28767,  28790,  28813,  28836,  28859,  28882,  28905,  28928,  28950,  28973,  28996,  29018,
     29041,  29063,  29085,  29107,  29130,  29152,  29174,  29196,  29218,  29240,  29261,  29283,  29305,  29326,  29348,  29369,
     29390,  29412,  29433,  29454,  29475,  29496,  29517,  29538,  29559,  29580,  29600,  29621,  29641,  29662,  29682,  29703,
     29723,  29743,  29763,  29783,  29803,  29823,  29843,  29863,  29882,  29902,  29921,  29941,  29960,  29980,  29999,  30018,
     30037,  30056,  30075,  30094,  30113,  30132,  30150,  30169,  30188,  30206,  30224,  30243,  30261,  30279,  30297,  30315,
     30333,  30351,  30369,  30387,  30405,  30422,  30440,  30457,  30475,  30492,  30509,  30527,  30544,  30561,  30578,  30595,
     30611,  30628,  30645,  30662,  30678,  30695,  30711,  30727,  30744,  30760,  30776,  30792,  30808,  30824,  30840,  30855,
     30871,  30887,  30902,  30918,  30933,  30948,  30964,  30979,  30994,  31009,  31024,  31039,  31054,  31068,  31083,  31098,
     31112,  31126,  31141,  31155,  31169,  31184,  31198,  31212,  31226,  31239,  31253,  31267,  31280,  31294,  31308,  31321,
     31334,  31348,  31361,  31374,  31387,  31400,  31413,  31426,  31438,  31451,  31464,  31476,  31489,  31501,  31513,  31526,
     31538,  31550,  31562,  31574,  31586,  31597,  31609,  31621,  31632,  31644,  31655,  31666,  31678,  31689,  31700,  31711,
     31722,  31733,  31744,  31754,  31765,  31776,  31786,  31797,  31807,  31817,  31828,  31838,  31848,  31858,  31868,  31878,
     31887,  31897,  31907,  31916,  31926,  31935,  31944,  31954,  31963,  31972,  31981,  31990,  31999,  32007,  32016,  32025,
     32033,  32042,  32050,  32059,  32067,  32075,  32083,  32091,  32099,  32107,  32115,  32123,  32130,  32138,  32145,  32153,
     32160,  32167,  32175,  32182,  32189,  32196,  32203,  32209,  32216,  32223,  32229,  32236,  32242,  32249,  32255,  32261,
     32267,  32274,  32280,  32285,  32291,  32297,  32303,  32308,  32314,  32319,  32325,  32330,  32335,  32340,  32346,  32351,
     32355,  32360,  32365,  32370,  32374,  32379,  32383,  32388,  32392,  32396,  32401,  32405,  32409,  32413,  32416,  32420,
     32424,  32428,  32431,  32435,  32438,  32441,  32445,  32448,  32451,  32454,  32457,  32460,  32462,  32465,  32468,  32470,
     32473,  32475,  32478,  32480,  32482,  32484,  32486,  32488,  32490,  32492,  32493,  32495,  32497,  32498,  32500,  32501,
     32502,  32503,  32505,  32506,  32506,  32507,  32508,  32509,  32510,  32510,  32511,  32511,  32511,  32512,  32512,  32512
};

/* Inline de Bruijn CTZ avoids __ctzsi2 libcall on ARMv6-M (input must be nonzero). */
static const uint8_t k_debruijn_ctz[32] = {
     0,  1, 28,  2, 29, 14, 24,  3, 30, 22, 20, 15, 25, 17,  4,  8,
    31, 27, 13, 23, 21, 19, 16,  7, 26, 12, 18,  6, 11,  5, 10,  9
};

static inline uint32_t midi_ctz32(uint32_t x) {
    return k_debruijn_ctz[((uint32_t)(x & (0u - x)) * 0x077CB531u) >> 27];
}

static inline int32_t midi_sine_q8(uint32_t index) {
    return (index < 2048u)
        ? (int32_t)k_sin16_q8[(index < 1024u) ? index : (2047u - index)]
        : -(int32_t)k_sin16_q8[(index < 3072u) ? (index - 2048u) : (4095u - index)];
}

static inline int16_t midi_sat_s16(int32_t x) {
    if (x > 32767) { return 32767; }
    if (x < -32768) { return -32768; }
    return (int16_t)x;
}

static inline uint16_t pan_left_q8(uint8_t pan) {
    return (pan <= 64u) ? 256u : (uint16_t)((((uint32_t)(127u - pan) * 260u) + 32u) >> 6);
}

static inline uint16_t pan_right_q8(uint8_t pan) {
    return (pan >= 64u) ? 256u : (uint16_t)((((uint32_t)pan * 256u) + 32u) >> 6);
}

static uint16_t calc_pitch_bend_q14(uint32_t bend) {
    uint32_t pos = (bend * 6145u) >> 14;
    uint32_t idx = pos >> 8;
    if (idx >= 24u) {
        return k_pitch_bend_q14[24];
    }
    uint32_t frac = pos & 255u;
    uint32_t a = k_pitch_bend_q14[idx];
    uint32_t b = k_pitch_bend_q14[idx + 1u];
    return (uint16_t)(a + (((b - a) * frac) >> 8));
}

static uint32_t calc_note_inc(uint8_t note, uint16_t pitch_q14) {
    uint32_t base = k_note_phase_inc[note & 0x7Fu];
    if (pitch_q14 == 16384u) {
        return base;
    }
    return (uint32_t)(((uint64_t)base * (uint64_t)pitch_q14) >> 14);
}

/* Trim low sine fundamentals linearly down to -8 dB at MIDI 24 so bass matches GM. */
static uint32_t note_gain_q8(uint8_t note) {
    if (note >= 60u) { return 256u; }
    if (note <= 24u) { return 102u; }
    return 102u + (((uint32_t)(note - 24u) * 274u) >> 6);
}

static uint8_t melodic_velocity(const midi_synth_t *m, uint8_t ch, uint8_t note, uint8_t vel) {
    const gm_env_t *env = &k_gm_env[m->chan[ch].program & 0x7Fu];
    uint32_t v = ((uint32_t)m->chan[ch].volume * (uint32_t)vel) >> 7;
    v = (v * (uint32_t)env->gain) >> 7;
    v = (v * note_gain_q8(note)) >> 8;
    return (v > 255u) ? 255u : (uint8_t)v;
}

static void reset_channels(midi_synth_t *m) {
    for (uint32_t i = 0u; i < MIDI_CHANNELS; ++i) {
        m->chan[i].pitch_q14 = 16384u;
        m->chan[i].program = 0u;
        m->chan[i].volume = 100u;
        m->chan[i].pan = 64u;
    }
}

void midi_synth_reset(midi_synth_t *m) {
    memset(m, 0, sizeof(*m));
    m->noise_seed = MIDI_NOISE_INIT;
    reset_channels(m);
}

static uint32_t alloc_voice_slot(const midi_synth_t *m) {
    uint32_t valid_mask = (1u << MIDI_MAX_VOICES) - 1u;
    uint32_t free_mask = (~m->active_mask) & valid_mask;
    if (free_mask != 0u) {
        return midi_ctz32(free_mask);
    }
    /* Steal the quietest releasing melodic voice first, then the quietest melodic voice. */
    uint32_t best = 0u;
    uint32_t best_score = 0xFFFFFFFFu;
    for (uint32_t i = 0u; i < MIDI_MAX_VOICES; ++i) {
        const midi_voice_t *v = &m->voice[i];
        uint32_t score = (uint32_t)v->velocity;
        if (v->channel == 9u) {
            score += 512u;
        } else if (v->sustain_level != 0u || v->attack_target != 0u) {
            score += 256u;
        }
        if (score < best_score) {
            best_score = score;
            best = i;
        }
    }
    return best;
}

static void release_voice(midi_synth_t *m, uint32_t slot) {
    midi_voice_t *v = &m->voice[slot];
    if (v->channel == 9u) {
        m->active_mask &= ~(1u << slot);
    } else {
        v->attack_target = 0u;
        v->sustain_level = 0u;
        v->decay_shift = 2u;
    }
}

static void midi_dispatch(midi_synth_t *m, uint8_t status, uint8_t d1, uint8_t d2) {
    uint8_t ch = status & 0x0Fu;
    uint8_t cmd = status >> 4;

    if (cmd == 0x9u && d2 != 0u) {
        /* Retrigger same channel + note cleanly. */
        uint32_t mask = m->active_mask;
        while (mask != 0u) {
            uint32_t i = midi_ctz32(mask);
            mask &= ~(1u << i);
            if (m->voice[i].channel == ch && m->voice[i].note == d1) {
                m->active_mask &= ~(1u << i);
                break;
            }
        }

        uint32_t slot = alloc_voice_slot(m);
        midi_voice_t *v = &m->voice[slot];
        v->channel = ch;
        v->note = d1;
        v->velocity_base = d2;
        v->sample_pos = 0u;
        v->phase = 0u;
        v->pan_l_q8 = pan_left_q8(m->chan[ch].pan);
        v->pan_r_q8 = pan_right_q8(m->chan[ch].pan);

        if (ch == 9u) {
            uint8_t dt = (d1 >= 35u && d1 <= 81u) ? k_drum_type_map[d1 - 35u] : DRUM_T_GENERIC;
            v->drum_type = dt;
            if (dt == DRUM_T_SNARE) {
                v->phase_inc = DRUM_INC_SNARE;
            } else if (dt == DRUM_T_RIDE) {
                v->phase_inc = DRUM_INC_RIDE;
            } else if (dt == DRUM_T_COWBELL) {
                v->phase_inc = DRUM_INC_COWBELL;
            } else {
                v->phase_inc = calc_note_inc(d1, m->chan[ch].pitch_q14);
            }
            uint32_t vel = ((uint32_t)m->chan[ch].volume * (uint32_t)d2) >> 7;
            v->velocity = (uint8_t)vel;
            v->u.drum.env = ((vel * DRUM_BODY_GAIN) >> 7) << 16;
            v->u.drum.punch = ((vel * DRUM_PUNCH_GAIN) >> 7) << 16;
            v->decay_shift = k_drum_decay[dt];
            m->active_mask |= (1u << slot);
            return;
        }

        v->drum_type = 0u;
        v->phase_inc = calc_note_inc(d1, m->chan[ch].pitch_q14);
        uint8_t vel = melodic_velocity(m, ch, d1, d2);
        const gm_env_t *env = &k_gm_env[m->chan[ch].program & 0x7Fu];
        v->sustain_level = (uint8_t)(((uint32_t)vel * (uint32_t)env->sustain_level * 328u) >> 16);
        if (env->attack_shift != 0u) {
            v->attack_target = vel;
            v->velocity = 0u;
            v->decay_shift = env->attack_shift;
        } else {
            v->attack_target = 0u;
            v->velocity = vel;
            v->decay_shift = env->decay_shift;
        }
        v->u.mel.gain_q8 = 0;
        v->u.mel.gain_inc = (int32_t)v->velocity;
        m->active_mask |= (1u << slot);
        return;
    }

    if (cmd == 0x8u || cmd == 0x9u) {
        if ((m->sustain_mask & (1u << ch)) != 0u) {
            return;
        }
        uint32_t mask = m->active_mask;
        while (mask != 0u) {
            uint32_t i = midi_ctz32(mask);
            mask &= ~(1u << i);
            if (m->voice[i].channel == ch && m->voice[i].note == d1) {
                release_voice(m, i);
                break;
            }
        }
        return;
    }

    if (cmd == 0xBu) {
        switch (d1) {
        case 0x07u: {
            m->chan[ch].volume = d2;
            uint32_t mask = m->active_mask;
            while (mask != 0u) {
                uint32_t i = midi_ctz32(mask);
                mask &= ~(1u << i);
                midi_voice_t *v = &m->voice[i];
                if (v->channel == ch) {
                    uint8_t nv = (ch == 9u)
                        ? (uint8_t)(((uint32_t)d2 * (uint32_t)v->velocity_base) >> 7)
                        : melodic_velocity(m, ch, v->note, v->velocity_base);
                    v->velocity = nv;
                    if (v->attack_target != 0u) {
                        v->attack_target = nv;
                    }
                }
            }
            break;
        }
        case 0x0Au:
            m->chan[ch].pan = d2 & 0x7Fu;
            break;
        case 0x40u:
            if ((d2 & 0x40u) != 0u) {
                m->sustain_mask |= (uint16_t)(1u << ch);
            } else {
                m->sustain_mask &= (uint16_t)~(1u << ch);
                uint32_t mask = m->active_mask;
                while (mask != 0u) {
                    uint32_t i = midi_ctz32(mask);
                    mask &= ~(1u << i);
                    if (m->voice[i].channel == ch) {
                        release_voice(m, i);
                    }
                }
            }
            break;
        case 0x78u:
        case 0x7Bu:
            m->active_mask = 0u;
            m->sustain_mask = 0u;
            break;
        case 0x79u:
            reset_channels(m);
            break;
        default:
            break;
        }
        return;
    }

    if (cmd == 0xCu) {
        m->chan[ch].program = d1 & 0x7Fu;
        uint32_t mask = m->active_mask;
        while (mask != 0u) {
            uint32_t i = midi_ctz32(mask);
            mask &= ~(1u << i);
            if (m->voice[i].channel == ch) {
                m->active_mask &= ~(1u << i);
            }
        }
        return;
    }

    if (cmd == 0xEu) {
        uint16_t pq14 = calc_pitch_bend_q14(((uint32_t)d2 << 7) | (uint32_t)d1);
        m->chan[ch].pitch_q14 = pq14;
        uint32_t mask = m->active_mask;
        while (mask != 0u) {
            uint32_t i = midi_ctz32(mask);
            mask &= ~(1u << i);
            midi_voice_t *v = &m->voice[i];
            if (v->channel == ch && ch != 9u) {
                v->phase_inc = calc_note_inc(v->note, pq14);
            }
        }
    }
}

void midi_synth_write_byte(midi_synth_t *m, uint8_t byte) {
    /* System real-time bytes (0xF8..0xFF) never affect running status or SysEx. */
    if (byte >= 0xF8u) {
        return;
    }
    if (byte == 0xF0u) {
        m->in_sysex = 1u;
        m->run_status = 0u;
        m->msg_len = 0u;
        return;
    }
    if (byte == 0xF7u) {
        m->in_sysex = 0u;
        return;
    }
    if (m->in_sysex) {
        if ((byte & 0x80u) == 0u) {
            return;
        }
        m->in_sysex = 0u;
    }

    if ((byte & 0x80u) != 0u) {
        if (byte < 0xF0u) {
            m->run_status = byte;
            m->msg[0] = byte;
            m->msg_pos = 1u;
            m->msg_len = ((byte & 0xE0u) == 0xC0u) ? 2u : 3u;
        } else {
            m->run_status = 0u;
            m->msg[0] = byte;
            m->msg_pos = 1u;
            m->msg_len = (byte == 0xF2u) ? 3u : ((byte == 0xF1u || byte == 0xF3u) ? 2u : 0u);
        }
        return;
    }

    if (m->msg_len == 0u) {
        if (m->run_status == 0u) {
            return;
        }
        m->msg[0] = m->run_status;
        m->msg_pos = 1u;
        m->msg_len = ((m->run_status & 0xE0u) == 0xC0u) ? 2u : 3u;
    }

    m->msg[m->msg_pos++] = byte;
    if (m->msg_pos >= m->msg_len) {
        if (m->msg[0] < 0xF0u) {
            midi_dispatch(m, m->msg[0], m->msg[1], (m->msg_len == 3u) ? m->msg[2] : 0u);
        }
        m->msg_len = 0u;
    }
}

void midi_synth_write_cmd(midi_synth_t *m, uint8_t cmd) {
    if (cmd == 0xFFu) {
        midi_synth_reset(m);
    }
}

static inline int32_t drum_noise(midi_synth_t *m) {
    uint32_t s = m->noise_seed;
    s = (s >> 1) ^ ((0u - (s & 1u)) & 0xD0000001u);
    m->noise_seed = s;
    return (int32_t)(int16_t)((s & 0xFFFFu) - 0x8000u) >> 8;
}

static inline int32_t drum_metal(midi_synth_t *m) {
    int32_t n = drum_noise(m);
    int32_t d1 = n - (int32_t)m->metal_d1;
    int32_t hp = d1 - (int32_t)m->metal_d2;
    m->metal_d1 = (int16_t)n;
    m->metal_d2 = (int16_t)d1;
    return hp >> 1;
}

/* Render 16 samples of one centered melodic voice into mono buffer (leaf .ramfunc). */
__attribute__((section(".ramfunc"), noinline))
static void midi_melodic_center16(midi_voice_t *v, int32_t acc[MIDI_BLOCK_SAMPLES]) {
    uint32_t phase = v->phase;
    uint32_t pinc  = v->phase_inc;
    int32_t  gain  = v->u.mel.gain_q8;
    int32_t  ginc  = v->u.mel.gain_inc;

    for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
        int32_t sv = midi_sine_q8(phase >> 20);
        phase += pinc;
        gain += ginc;
        acc[i] += (gain * sv) >> 16;
    }

    v->phase = phase;
    v->u.mel.gain_q8 = gain;
}

/* Render 16 samples of one panned melodic voice into stereo buffers (leaf .ramfunc). */
__attribute__((section(".ramfunc"), noinline))
static void midi_melodic_pan16(midi_voice_t *v,
                               int32_t acc_l[MIDI_BLOCK_SAMPLES],
                               int32_t acc_r[MIDI_BLOCK_SAMPLES]) {
    uint32_t phase = v->phase;
    uint32_t pinc  = v->phase_inc;
    int32_t  gain  = v->u.mel.gain_q8;
    int32_t  ginc  = v->u.mel.gain_inc;
    int32_t  pl    = (int32_t)v->pan_l_q8;
    int32_t  pr    = (int32_t)v->pan_r_q8;

    for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
        int32_t sv = midi_sine_q8(phase >> 20);
        phase += pinc;
        gain += ginc;
        int32_t s = (gain * sv) >> 16;
        acc_l[i] += (s * pl) >> 8;
        acc_r[i] += (s * pr) >> 8;
    }

    v->phase = phase;
    v->u.mel.gain_q8 = gain;
}

/* Render 16 samples of one percussion voice in Flash so drum switch runs once per block. */
__attribute__((noinline))
static void midi_drum_block16(midi_synth_t *m, midi_voice_t *v, uint32_t bit,
                              int32_t acc_l[MIDI_BLOCK_SAMPLES],
                              int32_t acc_r[MIDI_BLOCK_SAMPLES],
                              int32_t acc_m[MIDI_BLOCK_SAMPLES]) {
    uint32_t env   = v->u.drum.env;
    uint32_t punch = v->u.drum.punch;
    uint8_t  dsh   = v->decay_shift;
    uint32_t phase = v->phase;
    uint32_t pinc  = v->phase_inc;
    uint16_t spos  = v->sample_pos;
    int32_t  pl    = (int32_t)v->pan_l_q8;
    int32_t  pr    = (int32_t)v->pan_r_q8;
    uint32_t centered = (pl == 256 && pr == 256);

    int32_t tmp[MIDI_BLOCK_SAMPLES];

    switch (v->drum_type) {
    case DRUM_T_KICK:
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            int32_t amp = (int32_t)((env + punch) >> 16);
            uint32_t inc = pinc;
            if (spos < 512u) {
                inc += (pinc >> 7) * (uint32_t)(512u - spos);
            }
            phase += inc;
            int32_t s = amp * (midi_sine_q8(phase >> 20) >> 8);
            if (spos < 64u) {
                s += amp * drum_noise(m);
            }
            tmp[i] = s;
            env -= env >> dsh;
            punch -= punch >> 6;
            spos++;
        }
        break;
    case DRUM_T_SNARE:
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            int32_t amp = (int32_t)((env + punch) >> 16);
            phase += pinc;
            int32_t tone = midi_sine_q8(phase >> 20) >> 8;
            int32_t mix = ((drum_noise(m) * 7 + tone * 3) * 26) >> 8;
            tmp[i] = amp * mix;
            env -= env >> dsh;
            punch -= punch >> 6;
        }
        break;
    case DRUM_T_TOM:
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            int32_t amp = (int32_t)((env + punch) >> 16);
            phase += pinc;
            int32_t tone = midi_sine_q8(phase >> 20) >> 8;
            tmp[i] = amp * (tone + (drum_noise(m) >> 2));
            env -= env >> dsh;
            punch -= punch >> 6;
        }
        break;
    case DRUM_T_HIHAT_C:
    case DRUM_T_HIHAT_O:
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            int32_t amp = (int32_t)((env + punch) >> 16);
            tmp[i] = amp * drum_metal(m);
            env -= env >> dsh;
            punch -= punch >> 6;
        }
        break;
    case DRUM_T_CRASH:
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            int32_t amp = (int32_t)((env + punch) >> 16);
            tmp[i] = amp * (drum_metal(m) + drum_metal(m));
            env -= env >> dsh;
            punch -= punch >> 6;
        }
        break;
    case DRUM_T_RIDE:
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            int32_t amp = (int32_t)((env + punch) >> 16);
            phase += pinc;
            int32_t ping = midi_sine_q8(phase >> 20) >> 8;
            tmp[i] = amp * ((ping + drum_metal(m)) >> 1);
            env -= env >> dsh;
            punch -= punch >> 6;
        }
        break;
    case DRUM_T_COWBELL:
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            int32_t amp = (int32_t)((env + punch) >> 16);
            phase += pinc;
            tmp[i] = amp * (midi_sine_q8(phase >> 20) >> 8);
            env -= env >> dsh;
            punch -= punch >> 6;
        }
        break;
    default:
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            int32_t amp = (int32_t)((env + punch) >> 16);
            tmp[i] = amp * drum_noise(m);
            env -= env >> dsh;
            punch -= punch >> 6;
        }
        break;
    }

    if (centered) {
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            acc_m[i] += tmp[i];
        }
    } else {
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            acc_l[i] += (tmp[i] * pl) >> 8;
            acc_r[i] += (tmp[i] * pr) >> 8;
        }
    }

    v->phase = phase;
    v->u.drum.env = env;
    v->u.drum.punch = punch;
    v->sample_pos = (uint16_t)(v->sample_pos + MIDI_BLOCK_SAMPLES);
    if (env < (1u << 16)) {
        m->active_mask &= ~bit;
    }
}

void midi_synth_render16(midi_synth_t *m,
                         int16_t out_l[MIDI_BLOCK_SAMPLES],
                         int16_t out_r[MIDI_BLOCK_SAMPLES]) {
    uint32_t active = m->active_mask;
    if (active == 0u) {
        for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
            out_l[i] = 0;
            out_r[i] = 0;
        }
        return;
    }

    int32_t acc_l[MIDI_BLOCK_SAMPLES];
    int32_t acc_r[MIDI_BLOCK_SAMPLES];
    int32_t acc_m[MIDI_BLOCK_SAMPLES];
    for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
        acc_l[i] = 0;
        acc_r[i] = 0;
        acc_m[i] = 0;
    }

    do {
        uint32_t idx = midi_ctz32(active);
        uint32_t bit = 1u << idx;
        active ^= bit;

        midi_voice_t *v = &m->voice[idx];
        if (v->channel == 9u) {
            midi_drum_block16(m, v, bit, acc_l, acc_r, acc_m);
            continue;
        }

        uint16_t spos = v->sample_pos;
        if ((spos & 255u) == 0u && spos > 0u) {
            if (v->attack_target != 0u) {
                v->velocity = (uint8_t)(v->velocity + (((uint32_t)(v->attack_target - v->velocity) >> v->decay_shift) | 1u));
                if (v->velocity >= v->attack_target) {
                    v->velocity = v->attack_target;
                    v->attack_target = 0u;
                    v->decay_shift = k_gm_env[m->chan[v->channel].program & 0x7Fu].decay_shift;
                }
            } else if (v->velocity > v->sustain_level) {
                v->velocity = (uint8_t)(v->velocity - (((uint32_t)(v->velocity - v->sustain_level) >> v->decay_shift) | 1u));
            }
            v->u.mel.gain_inc = (((int32_t)v->velocity << 8) - v->u.mel.gain_q8) >> 8;
            if (v->velocity == 0u && v->u.mel.gain_q8 < 256) {
                m->active_mask &= ~bit;
                continue;
            }
        }
        v->sample_pos = (uint16_t)(spos + MIDI_BLOCK_SAMPLES);

        if (v->pan_l_q8 == 256u && v->pan_r_q8 == 256u) {
            midi_melodic_center16(v, acc_m);
        } else {
            midi_melodic_pan16(v, acc_l, acc_r);
        }
    } while (active != 0u);

    for (uint32_t i = 0u; i < MIDI_BLOCK_SAMPLES; ++i) {
        int32_t mono = acc_m[i];
        out_l[i] = midi_sat_s16((acc_l[i] + mono) >> 2);
        out_r[i] = midi_sat_s16((acc_r[i] + mono) >> 2);
    }
}
