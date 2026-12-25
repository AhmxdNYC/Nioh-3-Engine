// generated 2026-12-22 from the move profiles: move files without a single attack (crows, corpses, villagers, body parts, menu actors). Their positions say nothing about
// where a fighter can stand (a crow sits on a roof), see scatter.h / FINDINGS 2026-12-22.
#ifndef HARMLESS_GEN_H
#define HARMLESS_GEN_H
#include <stdint.h>
static const uint32_t kElNoAtk[] = {
    0x005C54CCu,   // unknown
    0x01FE82EEu,   // unknown
    0x04DD9527u,   // CL_CROW_00
    0x070B4CD5u,   // unknown
    0x0B0FE210u,   // unknown
    0x0C9474FFu,   // CE_JIGOKU_SHITAI_00
    0x0D57172Fu,   // DB_NOUMIN_F_00
    0x0EE70353u,   // unknown
    0x136D40B1u,   // unknown
    0x16ABD827u,   // unknown
    0x19C545EEu,   // CE_BIWABOKUBOKU_00
    0x1AFD4D59u,   // CE_KODAMA_00
    0x1D75D1DDu,   // unknown
    0x1EF088FEu,   // CE_KASYA_WHEEL_00
    0x248ADFC8u,   // CE_SORANAKI_ARM_L_00
    0x25F5C14Du,   // CE_RYOUMENSUKUNA_00
    0x279FA85Fu,   // unknown
    0x2D40E76Bu,   // unknown
    0x2EC9B17Eu,   // CL_CROW_GROUP_00
    0x33E5A7CAu,   // unknown
    0x34BD693Du,   // unknown
    0x35976DE2u,   // CE_GEDOUHEI_00
    0x39CDB33Cu,   // CE_ENKI_00
    0x3C8C2876u,   // unknown
    0x47FE6367u,   // CE_TSURARAONNA_00
    0x54956504u,   // unknown
    0x559B1266u,   // unknown
    0x57C3D850u,   // CP_HUMAN_COMMON
    0x5B649FE0u,   // CM_CHONIN_F_00
    0x603614D8u,   // unknown
    0x6D3C57A5u,   // CP_HUMAN_SUBWP
    0x6ED1A99Bu,   // unknown
    0x71D98F63u,   // unknown
    0x752E5966u,   // CP_HUMAN_COMMON
    0x7A898287u,   // CP_HUMAN_COMMON (guess)
    0x8CE3DDD1u,   // unknown
    0x92EE784Bu,   // unknown
    0x9836EB1Au,   // unknown
    0x9A03F34Au,   // CP_HUMAN_COMMON
    0x9BCFDDF3u,   // CP_HUMAN_COMMON
    0x9FAF3DB1u,   // unknown
    0xA02C2366u,   // unknown
    0xA0AA0A59u,   // CE_ONIBI_00
    0xA50017BDu,   // CE_ONI_00 (guess)
    0xAD78DF6Bu,   // CP_HUMAN_COMMON
    0xB46C2B99u,   // CE_ONIBI_00
    0xB542B23Bu,   // CE_KASYA_00
    0xB70A9204u,   // CP_HUMAN_COMMON
    0xB8C3472Au,   // unknown
    0xB8D1358Cu,   // CE_SHIKIGAMI_00
    0xBDF42C8Du,   // unknown
    0xBF28673Du,   // unknown
    0xBF66BA01u,   // CE_KARAKASA_00
    0xC65CF756u,   // unknown
    0xCB2DB570u,   // unknown
    0xCE576129u,   // DB_NOUMIN_F_00
    0xCFFC973Cu,   // CN_HISAHIDE_HEIFUKU
    0xD20E58E4u,   // CP_HUMAN_COMMON
    0xD7A5E1C4u,   // unknown
    0xD9A6DEA1u,   // unknown
    0xDB0158E0u,   // unknown
    0xDE9723B1u,   // unknown
    0xE0F6BB53u,   // CN_TOYO
    0xF7B2946Au,   // unknown
    0xFCC1B450u,   // unknown
};
// never an enemy: not counted as one either
static const uint32_t kElAmbient[] = {0x04DD9527u /* CL_CROW_00 */, 0x0D57172Fu /* DB_NOUMIN_F_00 */, 0x1AFD4D59u /* CE_KODAMA_00 */, 0x2EC9B17Eu /* CL_CROW_GROUP_00 */, 0x5B649FE0u /* CM_CHONIN_F_00 */, 0xCE576129u /* DB_NOUMIN_F_00 */,
    // 2026-12-22 (user: corpses, crows and NPCs must not affect the adds): more animals, spirits, NPCs, lying corpses and loose body parts
    0x3C67F836u /* CL_CROW_00 */, 0x4F06E3ECu /* CS_NEKO_00 cat */, 0x138AD863u /* CS_SHINROKU_00 */, 0x62CCE15Cu, 0x65E44E9Fu /* CS_HOUOU_HOU_00 */, 0x8347B838u /* CS_HOUOU_OU_00 */, 0xBC336B8Au /* CS_KURAMATENGU_00 */,
    0xCFFC973Cu /* CN_HISAHIDE_HEIFUKU */, 0xE0F6BB53u /* CN_TOYO */, 0x776C5470u /* CE_KODAMA_00 */, 0x52D75C87u, 0xD4445309u /* CE_SUDAMA_00 merchant */, 0x71D95C3Cu, 0x8866ADC0u /* CE_NURIKABE_00 wall */,
    0x67E2408Au, 0xC9ACFEC0u, 0x027B34C9u, 0xCE81267Du, 0xD44F5CA1u, 0x9FAF3DB1u /* Scampuss */, 0xB8C3472Au, 0x9B844D07u, 0x7880FF77u /* Chijiko, Saoirse */,
    0x0C9474FFu /* CE_JIGOKU_SHITAI_00 corpse */, 0x1EF088FEu /* CE_KASYA_WHEEL_00 */, 0x248ADFC8u /* CE_SORANAKI_ARM_L_00 */};
#endif
