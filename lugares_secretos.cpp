// Lugares Secretos: addon do Kerosene para GTA VI (Xbox 1.0.2.1).
// - Teleporta para interiores escondidos / de missao / fora do mapa (OVNI, laboratorio dos aliens, escritorio no ceu...).
//   Coordenadas: lista publica de interiores (Alchyy/RAGE-Strings-Resources-Discoveries, GTA6/Coordinates/interiors.txt).
// - Spawna perto do personagem objetos raros do jogo (ninho de ovos alien, OVNI, planetas...) ou qualquer modelo pelo nome.
// Interiores inteiros nao podem ser movidos: o jogo os prende no lugar; por isso eles vem com teleporte.
// Compile com build.bat e copie LugaresSecretos.asi para a pasta mods, ao lado de Kerosene.asi.
#define NOMINMAX
#include "kerosene_addon.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <tlhelp32.h>

#include <string>
#include <vector>

#include "natives.h"

namespace {
const KeroseneApiV1* g_api = nullptr;

// ---- chave de modelo: MurmurHash3 x64_128 (seed 0) do nome em minusculas, 64 bits de baixo -------------------
uint64_t rotl64(uint64_t x, int r) { return (x << r) | (x >> (64 - r)); }
uint64_t fmix64(uint64_t k) {
    k ^= k >> 33; k *= 0xff51afd7ed558ccdull; k ^= k >> 33; k *= 0xc4ceb9fe1a85ec53ull; k ^= k >> 33;
    return k;
}
uint64_t modelKey(const char* name) {
    std::string s(name);
    for (char& ch : s) ch = char(tolower((unsigned char)ch));
    const uint8_t* data = reinterpret_cast<const uint8_t*>(s.data());
    const size_t len = s.size(), nblocks = len / 16;
    uint64_t h1 = 0, h2 = 0;
    const uint64_t c1 = 0x87c37b91114253d5ull, c2 = 0x4cf5ad432745937full;
    for (size_t i = 0; i < nblocks; i++) {
        uint64_t k1, k2;
        memcpy(&k1, data + i * 16, 8);
        memcpy(&k2, data + i * 16 + 8, 8);
        k1 *= c1; k1 = rotl64(k1, 31); k1 *= c2; h1 ^= k1;
        h1 = rotl64(h1, 27); h1 += h2; h1 = h1 * 5 + 0x52dce729;
        k2 *= c2; k2 = rotl64(k2, 33); k2 *= c1; h2 ^= k2;
        h2 = rotl64(h2, 31); h2 += h1; h2 = h2 * 5 + 0x38495ab5;
    }
    const uint8_t* tail = data + nblocks * 16;
    uint64_t k1 = 0, k2 = 0;
    switch (len & 15) {
        case 15: k2 ^= uint64_t(tail[14]) << 48; [[fallthrough]];
        case 14: k2 ^= uint64_t(tail[13]) << 40; [[fallthrough]];
        case 13: k2 ^= uint64_t(tail[12]) << 32; [[fallthrough]];
        case 12: k2 ^= uint64_t(tail[11]) << 24; [[fallthrough]];
        case 11: k2 ^= uint64_t(tail[10]) << 16; [[fallthrough]];
        case 10: k2 ^= uint64_t(tail[9]) << 8; [[fallthrough]];
        case 9: k2 ^= uint64_t(tail[8]); k2 *= c2; k2 = rotl64(k2, 33); k2 *= c1; h2 ^= k2; [[fallthrough]];
        case 8: k1 ^= uint64_t(tail[7]) << 56; [[fallthrough]];
        case 7: k1 ^= uint64_t(tail[6]) << 48; [[fallthrough]];
        case 6: k1 ^= uint64_t(tail[5]) << 40; [[fallthrough]];
        case 5: k1 ^= uint64_t(tail[4]) << 32; [[fallthrough]];
        case 4: k1 ^= uint64_t(tail[3]) << 24; [[fallthrough]];
        case 3: k1 ^= uint64_t(tail[2]) << 16; [[fallthrough]];
        case 2: k1 ^= uint64_t(tail[1]) << 8; [[fallthrough]];
        case 1: k1 ^= uint64_t(tail[0]); k1 *= c1; k1 = rotl64(k1, 31); k1 *= c2; h1 ^= k1;
    }
    h1 ^= len; h2 ^= len;
    h1 += h2; h2 += h1;
    h1 = fmix64(h1); h2 = fmix64(h2);
    h1 += h2;
    return h1;
}

Vector3 vec(float x, float y, float z) { return Vector3{x, y, z, 0.f}; }
Ped me() { return PLAYER::PLAYER_PED_ID(); }
void say(const char* fmt, const char* a = "") {
    char t[256];
    snprintf(t, sizeof t, fmt, a);
    g_api->notify(g_api->context, t);
    g_api->log(g_api->context, KEROSENE_LOG_INFO, t);
}

// ---- lugares ---------------------------------------------------------------------------------------------------
struct Place { const char* name; const char* desc; float x, y, z; const char* mlo = nullptr; float spawnAbove = 0.f; };
const Place kAliens[] = {
    {"Interior Do OVNI", "Dentro da nave alien (INT_UFO_1), no ceu.", -5029.4f, -2429.4f, 159.1f, "int_ufo_1_gfa_bespoke"},
    {"Laboratorio Subaquatico (Aliens)", "Underwater Research Facility, no fundo do mar (INT_LAB_1).", -8784.3f, -6747.8f, -33.6f, "int_lab_1_gfa_bespoke"},
    {"Laboratorio Secreto Subterraneo", "Laboratorio sem nome, embaixo da terra (INT_LAB_2).", -5719.3f, -1560.0f, -16.8f, "int_lab_2_gfa_bespoke"},
    {"Galpao Da Conspiracao Alien", "Galpao com decoracao de conspiracao alien (INT_SHD_1).", -4536.2f, -2379.9f, 2.9f, "int_shd_1_gfa_bespoke"},
    {"Base De Radar Mill Station", "Base de radar perto da area do OVNI (TW7_02_ABD_1).", -4931.6f, -2544.3f, 3.0f, "tw7_02_abd_1_gfa_bespoke"},
};
const Place kBunkers[] = {
    {"Bunker Do Presidente", "Presidential Bunker, na Sharktooth Island (NB_WEI01_BKR_1).", 132.4f, 5294.0f, 3.5f, "nb_wei01_bkr_1_gfa_bespoke"},
    {"Escritorio Do Presidente (820 m)", "O escritorio do presidente, guardado a 820 m de altura (INT_OFF_3).", -1377.6f, 617.2f, 823.4f, "int_off_3_gfa_bespoke"},
    {"IAA Black Site", "Base secreta da IAA (MA_MAR05_BKR_1).", -5708.4f, -1637.0f, 5.3f, "ma_mar05_bkr_1_gfa_bespoke"},
    {"Bunker Secreto Do Norte (clones?)", "Bunker sem nome bem ao norte (FH_SDF02_BKR_1).", -1781.8f, 8535.2f, 6.9f, "fh_sdf02_bkr_1_gfa_bespoke"},
    {"Bunker Secreto Da Mata (clones?)", "Bunker sem nome no interior (NB_RNF01_BKR_1).", -2527.3f, 5454.1f, 34.6f, "nb_rnf01_bkr_1_gfa_bespoke"},
    {"Bunker Abandonado (Entrada)", "Abandoned Scatter, andar de cima (MA_MAR02_BKR_2 GFA).", -2652.1f, -4174.6f, 2.6f, "ma_mar02_bkr_2_gfa_bespoke"},
    {"Bunker Abandonado (Embaixo)", "Andar de baixo, onde o elevador da (MA_MAR02_BKR_2 GFB).", -2656.0f, -4190.8f, -6.5f, "ma_mar02_bkr_2_gfb_bespoke"},
    {"Bunker Abandonado (Subsolo)", "O nivel mais fundo (MA_MAR02_BKR_2 E1).", -2641.5f, -4155.1f, -3.9f, "ma_mar02_bkr_2_e1_bespoke"},
    {"Base Militar Mile Zero (Hangar)", "Mile Zero Air Station: hangar da base aerea (TR_ABI18_HNG_1).", -7177.9f, -6867.5f, 4.1f, "tr_abi18_hng_1_gfa_bespoke"},
    {"Base Militar Mile Zero (Tunel)", "Tunel da base (TR_ABI18_TUN_1).", -7160.4f, -6921.7f, 4.1f, "tr_abi18_tun_1_bespoke"},
    {"Base Militar Mile Zero (Corredor)", "Corredores da base (TR_ABI18_COR_1).", -7212.5f, -7011.0f, 4.1f, "tr_abi18_cor_1_gfa_bespoke"},
    {"Base Militar Mile Zero (Escritorio)", "Escritorio da base (INT_OFF_1).", -6976.9f, -6599.2f, 3.9f, "int_off_1_f1a_bespoke"},
};
const Place kKey[] = {
    {"Casa Do Jason", "A casa do Jason, nas Keys (KY35_HSE_1).", -2351.6f, -5522.8f, 8.4f, "ky35_hse_1_gfa_bespoke"},
    {"Barco-Casa Do Raul (Golpes)", "Onde voce prepara os golpes com o Raul (INT_HSB_1).", -785.5f, -1984.7f, 1.3f, "int_hsb_1_gfa_bespoke"},
    {"Esconderijo La Polilla Negra", "Safehouse La Polilla Negra (INT_GRG_3).", -4582.7f, -2945.8f, 2.4f, "int_grg_3_gfa_bespoke"},
    {"Stash House Do Kolt", "Esconderijo do Kolt (TW10_07B_STH_1).", -6364.7f, 4329.2f, 12.9f, "tw10_07b_sth_1_gfa_bespoke"},
    {"Mansao Da Cecilia", "Cecilia's Mansion (TW5_15_MAN_1).", -1417.3f, 3367.7f, 33.7f, "tw5_15_man_1_gfa_bespoke"},
    {"Brian's Boatworks", "Oficina de barcos do Brian (KY41_FEN_1).", -2519.2f, -5888.1f, 3.7f, "ky41_fen_1_gfa_bespoke"},
    {"Academia Venus Fitness (Maromba)", "A academia dos marombas de Ocean Beach (SB21_GYM_1).", 1599.9f, 365.8f, 4.3f, "sb21_gym_1_gfa_bespoke"},
    {"Academia Ajax", "Outra academia (NB24_GYM_2).", 1407.9f, 1776.2f, 7.4f, "nb24_gym_2_gfa_bespoke"},
    {"Ocean Beach (Rua Principal)", "O coracao de Ocean Beach, em Vice City.", 1564.5f, 216.9f, 3.1f, nullptr},
    {"Ocean Bay Apartments", "Predio de Ocean Beach (SB01C_APT_1).", 2037.6f, 963.6f, 4.3f, "sb01c_apt_1_bespoke"},
    {"Oceanario De Vice City", "Vice City Oceanarium (VK04_LOK_2).", -14.1f, -1746.6f, 8.6f, "vk04_lok_2_gfa"},
};
const Place kMaps[] = {
    {"Freedom City (A 'Liberty City')", "A cidade escondida do minigame de zumbi (Street Trash). Fica no ceu, fora do mapa.", 2238.7f, -6513.2f, 155.0f, "sea_cargo_02_survivor_city"},
    {"Ilha Secreta — Proximo Ao Farol (s06_w20)", "Parte alta da ilha escondida no oeste, proximo ao farol e cabana (s06_w20).", -9912.5f, -2809.7f, 15.5f, "s06_w20"},
    {"Ilha Secreta — Cabana Na Floresta (LGS)", "Cabana de madeira na floresta da ilha secreta (s06_w20).", -9981.8f, -2727.0f, 11.0f, "s06_w20"},
    {"Fase Dos Veados — Centro / Bandeira (s05_w18)", "Centro da fase de caca aos veados perto da bandeira americana (s05_w18_lgs_level_01).", -8761.7f, -2103.4f, 17.0f, "s05_w18_lgs_level_01"},
    {"Ilha Secreta — Fase 2 (LGS Level 2)", "Trilha e mata da ilha secreta fora do mapa (s05_w19_lgs_level_02).", -9468.7f, -2319.6f, 35.3f, "s05_w19_lgs_level_02"},
    {"Ilha Secreta — Fase 3 (Acampamento Na Praia)", "Acampamento escondido entre pinheiros na praia da ilha secreta (s05_w18_lgs_level_03).", -9142.5f, -2487.7f, 4.5f, "s05_w18_lgs_level_03"},
    {"Cabana Secreta Da Montanha (Interior)", "Interior de cabana de madeira escondida na serra (fh_shl_07_temp_cabinr).", -3555.6f, 8150.8f, 78.5f, "fh_shl_07_interior_mapint_fh_shl_07_temp_cabinr_milo_"},
    {"Cabana Secreta Do Pantano (Interior)", "Interior de cabana escondida no pantano (ma_mar_03_cabin).", -3438.9f, -4524.2f, 4.9f, "ma_mar_03_interior_mapint_ma_mar_03_cabin_milo_"},
};
const Place kHidden[] = {
    {"Casa Escondida (Downtown)", "Casa sem nome (INT_HSE_14).", -691.4f, -123.9f, 100.1f, "int_hse_14_gfa_bespoke"},
    {"Malibu Club (Centro MILO)", "Interior do Malibu Club no centro do _milo_ (INT_CLB_1).", 1387.2f, 1566.1f, 317.3f, "int_clb_1_gfa_bespoke"},
    {"Lanchonete Telenovela (Ceu 72 m)", "Cenario de lanchonete de telenovela no ceu sobre o mar (INT_DEL_26).", 1933.2f, -7047.5f, 72.2f, "int_del_26_gfa_bespoke"},
    {"Hangar Escondido", "Hangar sem nome (INT_HNG_2).", -1628.4f, 3502.6f, 32.7f, "int_hng_2_gfa_bespoke"},
    {"Navio Lazaretto", "Dentro do navio de cruzeiro Lazaretto (INT_SHP_3).", 413.8f, -309.0f, 38.1f, "int_shp_3_f1a"},
    {"Iate Platypus IV", "Dentro do iate Platypus IV (INT_SHP_4).", -720.0f, 6925.1f, 30.7f, "int_shp_4_gfa"},
};
const Place kUnderwater[] = {
    {"Navio Do Tesouro Afundado (Proa)", "Parte superior do grande navio do tesouro naufragado (-8 m). Spawna acima.", -6502.0f, -4397.1f, -8.1f, "sea_tr_01_treasure_ship_sunk", 4.5f},
    {"Navio Do Tesouro Afundado (Meio)", "Conves central do navio do tesouro afundado (-27 m). Spawna acima.", -6479.0f, -4350.9f, -27.1f, "sea_tr_01_treasure_ship_sunk", 8.0f},
    {"Navio Do Tesouro Afundado (Fundo)", "Parte mais funda do navio do tesouro naufragado (-34 m). Spawna acima.", -6445.2f, -4291.1f, -34.3f, "sea_tr_01_treasure_ship_sunk", 8.0f},
    {"Barco Afundado (Vice Keys)", "Barco naufragado nas Vice Keys (-14 m). Spawna acima.", -133.8f, -3471.6f, -14.0f, "vk_06_vk_06_before_party_sunken_boat", 6.0f},
    {"Moto De Stunt Afundada (Ocean Beach)", "Moto afundada perto de Ocean Beach (-4 m). Spawna acima.", 1522.8f, -279.4f, -4.2f, "sb_38_sb_38_stunt_bike_sunk", 2.5f},
    {"Porta-Avioes No Mar (Em Cima)", "Posicao exata do porta-avioes no mar (sea_carrier_instances_0).", -7784.6f, -3401.0f, -4.0f, "sea_carrier", 8.0f},
    {"Plataforma De Petroleo (Em Cima)", "Posicao exata da plataforma de petroleo (sea_oilrig_hd_1).", -9768.5f, 2444.4f, 1.6f, "sea_oilrig", 8.0f},
    {"Navio Cargueiro (Em Cima)", "Posicao exata do navio cargueiro no mar (sea_cargo_02_hd_0).", 1626.9f, -6356.9f, 1.6f, "sea_cargo_02", 8.0f},
    {"Navio De Cruzeiro (Em Cima)", "Posicao exata do grande navio de cruzeiro (sea_city_01_cship_med).", 4632.9f, -3707.4f, 17.7f, "sea_city_01_cship_med", 6.0f},
    {"Iate No Mar (Em Cima)", "Posicao exata do iate em alto-mar (sea_yacht_hd_1).", 3420.2f, 2558.4f, 0.2f, "sea_yacht", 6.0f},
    {"Lab Subaquatico (Sul -43 m)", "Por fora/acima do laboratorio subaquatico sul (-43 m).", -8772.7f, -6754.1f, -42.8f, "sea_tr_03_interior_int_lab_1", 10.0f},
    {"Lab Subaquatico (Keys -37 m)", "Por fora/acima do laboratorio subaquatico das Keys (-37 m).", -1444.7f, -6873.4f, -37.3f, "sea_tr_05_interior_int_lab_1", 10.0f},
    {"Lab Subaquatico (Oeste -29 m)", "Por fora/acima do laboratorio subaquatico oeste (-29 m).", -9680.0f, 3353.0f, -29.0f, "lo_mwb_01_interior_int_lab_1", 9.0f},
    {"Lab Subaquatico (Nordeste -28 m)", "Por fora/acima do laboratorio subaquatico nordeste (-28 m).", 839.9f, 5490.4f, -27.8f, "sea_fh_east_interior_int_lab_1", 9.0f},
    {"Lab Subaquatico (Naufragio -24 m)", "Por fora/acima do laboratorio perto do navio afundado (-24 m).", -7625.0f, -4805.3f, -24.0f, "sea_tr_01_interior_int_lab_1", 8.0f},
    {"Kraken / Barco No Fundo Do Mar", "Barco/Kraken submerso na costa de Vice City (-44 m). Spawna acima.", 1048.1f, -2652.6f, -44.4f, "sea_city_01", 10.0f},
    {"Navio Inteiro No Fundo Do Mar", "Navio inteiro afundado no sudoeste (-37 m). Spawna acima.", -4354.0f, -8106.3f, -37.3f, "sea_tr_04", 10.0f},
};
const Place kCaves[] = {
    {"Caverna Karst Subterranea (Com Luz)", "Caverna natural de calcario (lo_slv_01_karst_cave) — liga lanterna forte automaticamente!", -4476.6f, 2763.4f, 4.0f, "lo_slv_01_karst_cave"},
    {"Gruta / Caverna Gigante (Estrutura Madeira)", "Grande caverna subterranea na estrutura de madeira (lo_slv_01_cavern).", -4524.7f, 2700.4f, 4.8f, "lo_slv_01_cavern"},
};
const Place kTelenovela[] = {
    {"Apartamento Secreto Do Jason (252 m)", "Crashpad secreto do Jason no alto de Downtown (dn_31_jason_crashpad).", -240.0f, -192.1f, 252.4f, "dn_31_jason_crashpad"},
    {"Palco De Telenovela (Em Cima Do Palco)", "Estudio/palco secreto de telenovela (lo_dhl_02_telenovela_stage).", -4353.8f, 5563.3f, 131.5f, "lo_dhl_02_telenovela_stage"},
    {"Rua E Casa De Telenovela No Mar (89 m)", "Cenario de rua e casa fora do mapa sobre o oceano (sea_tr_05_telenovella_streetscenes).", 1566.0f, -7060.0f, 89.3f, "sea_tr_05_telenovella_streetscenes"},
};
const Place kMysteries[] = {
    {"Laboratorio Secreto Do Pantano", "Laboratorio escondido no pantano (ma_mar03_lab_1).", -3972.8f, -4096.2f, 3.9f, "ma_mar03_lab_1_gfa_bespoke"},
    {"Lab De Drogas Queimado 1", "Interior de laboratorio incendiado (int_drg_3).", -1978.2f, 836.4f, 3.7f, "int_drg_3_gfa_bespoke"},
    {"Lab De Drogas Queimado 2", "Outro laboratorio incendiado (int_drg_1).", -2677.7f, 545.0f, 4.4f, "int_drg_1_gfa_bespoke"},
    {"Prisao (Saida Da Lucia)", "Area da penitenciaria / cena de saida (lo_pri_01_telenovela_release).", -4946.0f, 1741.8f, 26.0f, "lo_pri_01_telenovela_release"},
    {"Torre De Vigia De Incendio (280 m)", "Torre de observacao no alto da montanha (fh_shl_02_firewatch_tower).", -4253.1f, 6546.4f, 279.8f, "fh_shl_02_firewatch_tower"},
    {"Paraquedista Morto Na Montanha (360 m)", "Easter egg do paraquedista no pico (fh_shl_03_ec_dead_parachute_01).", -3353.2f, 6232.8f, 359.9f, "fh_shl_03_ec_dead_parachute_01"},
    {"Lobby Do Estadio De Vice City", "Saguao interno do estadio (dn_05_stadiumlobby).", -252.7f, 420.6f, 12.2f, "dn_05_stadiumlobby"},
    {"Shopping De Ocean Beach", "Interior estrutural do shopping (sb_27_mallext1_structure).", 1628.9f, 324.9f, 14.7f, "sb_27_mallext1_structure"},
    {"Navio De Cruzeiro No Mar (Conveses)", "Grande cruzeiro em alto-mar com 4 andares (sea_city_01_cship_med).", 4583.3f, -3665.8f, 29.9f, "int_shp_2_gfa"},
};

// ---- IPLs: o jogo so desenha um interior ou um mapa escondido se o "IPL" dele estiver ligado ---------------------
// Lista de IPLs com posicao: Alchyy/RAGE-Strings-Resources-Discoveries (GTA6/Coordinates/ipl_*.txt), em ipls.txt
// na pasta do addon. Ao teleportar, liga todos os IPLs perto do destino.
struct Ipl { float x, y, z; uint32_t hash; uint64_t key; std::string name; };
std::vector<Ipl> g_ipls;
bool g_iplsLoaded = false;
uint32_t joaat(const char* s) {
    uint32_t h = 0;
    for (; *s; s++) { h += uint8_t(tolower((unsigned char)*s)); h += h << 10; h ^= h >> 6; }
    h += h << 3; h ^= h >> 11; h += h << 15;
    return h;
}
void loadIpls() {
    if (g_iplsLoaded) return;
    g_iplsLoaded = true;
    char dir[512] = {};
    if (g_api->get_data_dir(g_api->context, dir, sizeof dir) != KEROSENE_OK) return;
    std::string path(dir);
    if (!path.empty() && path.back() != '\\' && path.back() != '/') path += '\\';
    path += "ipls.txt";
    FILE* f = fopen(path.c_str(), "r");
    if (!f) { g_api->log(g_api->context, KEROSENE_LOG_WARNING, ("sem " + path).c_str()); return; }
    char line[512];
    while (fgets(line, sizeof line, f)) {
        Ipl i{}; char name[400] = {};
        if (sscanf(line, " %f , %f , %f , %399s", &i.x, &i.y, &i.z, name) != 4) continue;
        i.name = name; i.hash = joaat(name); i.key = modelKey(name);
        g_ipls.push_back(i);
    }
    fclose(f);
    char t[160]; snprintf(t, sizeof t, "ipls: %zu carregados de %s", g_ipls.size(), path.c_str());
    g_api->log(g_api->context, KEROSENE_LOG_INFO, t);
}
int requestIplsForPlace(Vector3 c, float radius, const char* mloFilter) {
    loadIpls();
    int n = 0;
    std::string filt;
    if (mloFilter && *mloFilter) {
        filt = mloFilter;
        for (char& ch : filt) ch = char(tolower((unsigned char)ch));
        // tira sufixos _gfa_bespoke / _f1a_bespoke / _bespoke / _gfa para casar todos os IPLs relacionados (milo, lod, lights)
        for (const char* suf : {"_gfa_bespoke", "_gfb_bespoke", "_f1a_bespoke", "_e1_bespoke", "_bespoke", "_gfa"}) {
            const size_t sl = strlen(suf);
            if (filt.size() > sl && filt.compare(filt.size() - sl, sl, suf) == 0) {
                filt.resize(filt.size() - sl);
                break;
            }
        }
    }
    for (const Ipl& i : g_ipls) {
        const float dx = i.x - c.x, dy = i.y - c.y, dz = i.z - c.z;
        const bool isNear = (dx * dx + dy * dy <= radius * radius && fabsf(dz) <= 350.f);
        const bool matchName = !filt.empty() && i.name.find(filt) != std::string::npos;
        if (!isNear && !matchName) continue;
        // Provado no disassembly do game_scarlett_master.exe (0x4469F30 -> 0x23D7590):
        // REQUEST_IPL_HASH recebe chave 64-bit (name64 / MurmurHash3_64)!
        vh::invoke<void>(0x85651925A68983A5ull, uint64_t(i.key));
        n++;
    }
    if (mloFilter && *mloFilter) {
        vh::invoke<void>(0x85651925A68983A5ull, uint64_t(modelKey(mloFilter)));
        std::string milo = std::string(mloFilter) + "_milo_";
        vh::invoke<void>(0x85651925A68983A5ull, uint64_t(modelKey(milo.c_str())));
    }
    return n;
}
int requestIplsNear(Vector3 c, float radius) { return requestIplsForPlace(c, radius, nullptr); }
// O centro do interior: o IPL "..._milo_" mais perto do ponto (as coordenadas da lista sao da porta, do lado de fora).
bool g_enterInside = true;
bool miloNear(Vector3 c, float radius, Vector3* out, std::string* name) {
    loadIpls();
    float best = radius * radius; bool ok = false;
    for (const Ipl& i : g_ipls) {
        const size_t L = i.name.size();
        if (L < 6 || i.name.compare(L - 6, 6, "_milo_") != 0) continue;
        const float dx = i.x - c.x, dy = i.y - c.y, dz = i.z - c.z, d = dx * dx + dy * dy + dz * dz;
        if (d < best) { best = d; *out = vec(i.x, i.y, i.z); *name = i.name; ok = true; }
    }
    return ok;
}
int g_activeKey = 0, g_activeJoaat = 0;
int activeIplsNear(Vector3 c, float radius) {
    g_activeKey = g_activeJoaat = 0;
    for (const Ipl& i : g_ipls) {
        const float dx = i.x - c.x, dy = i.y - c.y;
        if (dx * dx + dy * dy > radius * radius || fabsf(i.z - c.z) > 250.f) continue;
        if (vh::invoke<BOOL>(0xEF42C48328864646ull, uint64_t(i.key))) g_activeKey++;
        if (vh::invoke<BOOL>(0xEF42C48328864646ull, uint64_t(i.hash))) g_activeJoaat++;
    }
    return g_activeKey + g_activeJoaat;
}

bool g_hasBack = false;
Vector3 g_back{};
float g_zAdjust = 0.f;
bool g_freeze = false;
const Place* g_pending = nullptr;

// ---- Chao Invisivel (automatico: so liga quando nao ha chao real e desliga sozinho se sair do lugar ou achar chao!) --
bool g_skyFloor = false;
float g_skyFloorZ = 150.f;
Vector3 g_skyFloorOrigin{};
KeroItem g_skyFloorItem = 0;
int g_skyCheckTick = 0;
bool g_infBreath = true;
bool g_caveLight = false;
int g_pinnedInterior = 0;
Hash g_pinnedRoom = 0;

void setSkyFloorState(bool on, float z = 0.f, Vector3 origin = {}) {
    g_skyFloor = on;
    if (on) {
        g_skyFloorZ = z;
        g_skyFloorOrigin = origin;
    }
    if (g_skyFloorItem && g_api) g_api->item_set_toggle(g_api->context, g_skyFloorItem, on ? 1 : 0);
}

bool groundZ(float x, float y, float fromZ, float* z);

void KEROSENE_CALL onTick(void*, double) {
    const Ped ped = me();
    if (!ped.valid() || !ENTITY::DOES_ENTITY_EXIST(ped)) return;

    if (g_infBreath) {
        PED::SET_PED_MAX_TIME_UNDERWATER(ped, 9999.f);
        PED::SET_PED_MAX_TIME_IN_WATER(ped, 9999.f);
    }

    // Lanterna forte para cavernas escuras (ex.: Karst Cave)
    if (g_caveLight) {
        const Vector3 cp = ENTITY::GET_ENTITY_COORDS(ped, TRUE);
        GRAPHICS::DRAW_LIGHT_WITH_RANGE(vec(cp.x, cp.y, cp.z + 1.2f), 255, 248, 235, 38.f, 18.f);
    }

    // Mantem interior pinado e sala forcada se estiver dentro de um lugar secreto
    if (g_pinnedInterior && INTERIOR::IS_VALID_INTERIOR(g_pinnedInterior)) {
        const Hash curRoom = INTERIOR::GET_ROOM_KEY_FROM_ENTITY(ped);
        if (curRoom != 0) g_pinnedRoom = curRoom;
        if (g_pinnedRoom != 0 && INTERIOR::GET_INTERIOR_FROM_ENTITY(ped) != g_pinnedInterior) {
            INTERIOR::FORCE_ROOM_FOR_ENTITY(ped, g_pinnedInterior, g_pinnedRoom);
            INTERIOR::RETAIN_ENTITY_IN_INTERIOR(ped, g_pinnedInterior);
        }
    }

    // Chao Invisivel automatico: impede cair no vazio, mas desliga SOZINHO se voce teleportar pra outro lugar ou pisar em chao real!
    if (g_skyFloor && !g_pending) {
        const Vector3 pos = ENTITY::GET_ENTITY_COORDS(ped, TRUE);
        const float dx = pos.x - g_skyFloorOrigin.x, dy = pos.y - g_skyFloorOrigin.y;
        if (dx * dx + dy * dy > 250.f * 250.f) {
            setSkyFloorState(false);
            return;
        }
        if ((++g_skyCheckTick % 30) == 0) {
            float gz = 0.f;
            if (groundZ(pos.x, pos.y, pos.z + 1.0f, &gz) && gz >= g_skyFloorZ - 2.0f && gz <= pos.z + 0.5f) {
                setSkyFloorState(false);
                return;
            }
        }
        const float minPedZ = g_skyFloorZ + 1.0f;
        if (pos.z < minPedZ) {
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(ped, vec(pos.x, pos.y, minPedZ), FALSE, FALSE, FALSE, 0.f);
        }
    }
}

bool groundZ(float x, float y, float fromZ, float* z) {
    alignas(16) float found[4] = {}, normal[4] = {};
    if (!vh::invoke<bool>(0x9CE61954D5D63565ull, vec(x, y, fromZ), reinterpret_cast<uint64_t>(found), reinterpret_cast<uint64_t>(normal))) return false;
    *z = found[0];
    return isfinite(*z) != 0;
}

// Coloca o personagem dentro da sala do interior, para o jogo desenhar o lugar (sem isso o jogo
// acha que voce esta "do lado de fora" e mostra so o vazio).
constexpr uint64_t kInteriorAtWithType = 0x5CC4EC3F5529E8F5ull, kInteriorByName = 0xABBC7BD3B2060572ull,
                   kInteriorLoc = 0xC3D4FD797BAE1782ull, kDisableInterior = 0x26FA619ECE2C18F9ull,
                   kLoadSphere = 0x40D0E830AEC0755Aull, kLoadStop = 0x63C1863CA574FEE6ull;
void enterRoom(Ped ped, int interior) {
    if (!interior) return;
    Hash room = INTERIOR::GET_ROOM_KEY_FROM_ENTITY(ped);
    if (!room) room = INTERIOR::GET_KEY_FOR_ENTITY_IN_ROOM(ped);
    // So chama FORCE_ROOM_FOR_ENTITY se tiver um hash de sala valido (room==0 e o limbo e esconde o interior!)
    if (room != 0) {
        INTERIOR::FORCE_ROOM_FOR_ENTITY(ped, interior, room);
        g_pinnedRoom = room;
    }
    INTERIOR::RETAIN_ENTITY_IN_INTERIOR(ped, interior);
    g_pinnedInterior = interior;
}
int findInterior(const Place* p, Vector3 at, Vector3* origin) {
    int id = 0;
    if (p && p->mlo) {
        const uint64_t key = modelKey(p->mlo);
        const uint32_t jh = joaat(p->mlo);
        id = vh::invoke<int>(kInteriorAtWithType, at, key);
        if (!id) id = vh::invoke<int>(kInteriorAtWithType, at, uint64_t(jh));
        if (!id) id = vh::invoke<int>(kInteriorByName, key);
        if (!id) id = vh::invoke<int>(kInteriorByName, uint64_t(jh));
    }
    if (!id) id = INTERIOR::GET_INTERIOR_AT_COORDS(at);
    if (!id) id = INTERIOR::GET_INTERIOR_FROM_COLLISION(at);
    if (!id) return 0;
    alignas(16) float pos[4] = {}; alignas(16) uint64_t nh[2] = {};
    vh::invoke<void>(kInteriorLoc, id, reinterpret_cast<uint64_t>(pos), reinterpret_cast<uint64_t>(nh));
    if (pos[0] != 0.f || pos[1] != 0.f) *origin = vec(pos[0], pos[1], pos[2]);
    return id;
}

void KEROSENE_CALL teleportJob(void*) {
    const Place* p = g_pending;
    if (!p) return;
    const Ped ped = me();
    const Vector3 from = ENTITY::GET_ENTITY_COORDS(ped, TRUE);
    Vector3 target = vec(p->x, p->y, p->z);
    ENTITY::FREEZE_ENTITY_POSITION(ped, TRUE);
    setSkyFloorState(false);
    g_caveLight = (p->mlo && (strstr(p->mlo, "karst") != nullptr || strstr(p->mlo, "cavern") != nullptr));
    g_pinnedInterior = 0;
    g_pinnedRoom = 0;
    const bool isUnderwater = (p->spawnAbove > 0.f);
    const bool longe = fabsf(target.x) > 8000.f || (target.x > 2000.f && target.y < -6000.f);
    const float iplRadius = longe ? 900.f : (isUnderwater ? 600.f : 350.f);
    // Se existe um _milo_ perto e Entrar Direto esta ativo (nao-subaquatico), usa o centro REAL do _milo_ (e NAO deixa origin sobrescrever!)
    Vector3 miloPos = target; std::string miloName;
    bool foundMilo = false;
    if (!isUnderwater && g_enterInside && miloNear(target, 250.f, &miloPos, &miloName)) {
        target = miloPos;
        foundMilo = true;
    }
    int asked = requestIplsForPlace(target, iplRadius, p->mlo);
    // 1) ir para perto e carregar cena + colisao adicional + interior
    vh::invoke<void>(kLoadStop);
    STREAMING::SET_FOCUS_POS_AND_VEL(target, vec(0.f, 0.f, 0.f));
    STREAMING::REQUEST_COLLISION_AT_COORD(target);
    STREAMING::REQUEST_ADDITIONAL_COLLISION_AT_COORD(target);
    const float hoverZ = isUnderwater ? (target.z + p->spawnAbove + g_zAdjust) : (target.z + 1.0f);
    ENTITY::SET_ENTITY_COORDS(ped, vec(target.x, target.y, hoverZ), FALSE, FALSE, FALSE, FALSE, 0.f);
    vh::invoke<BOOL>(kLoadSphere, target, 150.f, 0);
    int interior = 0; Vector3 origin = target; bool haveOrigin = false;
    for (int i = 0; i < 35; i++) {  // max ~3.5 s (antes travava 15-21 s esperando IS_LOAD_SCENE_LOADED!)
        WAIT(100);
        STREAMING::REQUEST_COLLISION_AT_COORD(target);
        STREAMING::REQUEST_ADDITIONAL_COLLISION_AT_COORD(target);
        if (!isUnderwater && !interior) {
            Vector3 o = target;
            interior = findInterior(p, target, &o);
            if (interior) {
                INTERIOR::PIN_INTERIOR_IN_MEMORY(interior);
                vh::invoke<void>(kDisableInterior, interior, FALSE);
                if (o.x != target.x || o.y != target.y) { origin = o; haveOrigin = true; }
                if (haveOrigin && g_enterInside && !foundMilo) {
                    asked += requestIplsForPlace(origin, 220.f, p->mlo);
                    STREAMING::SET_FOCUS_POS_AND_VEL(origin, vec(0.f, 0.f, 0.f));
                    vh::invoke<void>(kLoadStop);
                    vh::invoke<BOOL>(kLoadSphere, origin, 100.f, 0);
                    target = origin;
                    ENTITY::SET_ENTITY_COORDS(ped, vec(target.x, target.y, target.z + 1.0f), FALSE, FALSE, FALSE, FALSE, 0.f);
                }
            }
        }
        const bool ready = !interior || INTERIOR::IS_INTERIOR_READY(interior) != FALSE;
        const bool col = ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(ped) != FALSE;
        if (ready && col && i >= 6) break;
    }
    // 2) achar o chao fisico DENTRO do interior/caverna (NUNCA jogar pro teto/telhado ou superficie acima!)
    Vector3 to = vec(target.x, target.y, target.z + (isUnderwater ? p->spawnAbove : 0.25f) + g_zAdjust);
    float gz;
    bool hasGround = false;
    if (!isUnderwater) {
        // Pontos em espiral curta ao redor do alvo (centro, 1.5m, 3m, 5m)
        const float ox[9] = {0.f, 1.5f, -1.5f, 0.f, 0.f, 3.0f, -3.0f, 0.f, 0.f};
        const float oy[9] = {0.f, 0.f, 0.f, 1.5f, -1.5f, 0.f, 0.f, 3.0f, -3.0f};
        // Alturas de raycast ESTRITAMENTE de dentro da sala/caverna para baixo (nunca +10m que acerta telhado/morro!)
        const float probeDZ[4] = {1.1f, 0.2f, -1.2f, -3.0f};
        Vector3 bestAny = to;
        bool foundAny = false;
        for (int k = 0; k < 9 && !hasGround; k++) {
            const float px = target.x + ox[k], py = target.y + oy[k];
            for (int d = 0; d < 4; d++) {
                const float fromZ = target.z + probeDZ[d];
                if (!groundZ(px, py, fromZ, &gz)) continue;
                // Rejeita teto/telhado acima do alvo (gz > target.z + 1.4f) e quedas absurdas (gz < target.z - 12.f)
                if (gz > target.z + 1.4f || gz < target.z - 12.f) continue;
                const Vector3 cand = vec(px, py, gz + 0.30f + g_zAdjust);
                if (!foundAny) { bestAny = cand; foundAny = true; }
                // Se ja temos um interior valido, exige que o ponto esteja DENTRO dele!
                if (interior) {
                    const int candInt = INTERIOR::GET_INTERIOR_AT_COORDS(cand);
                    if (candInt == interior) {
                        to = cand;
                        hasGround = true;
                        break;
                    }
                } else {
                    to = cand;
                    hasGround = true;
                    break;
                }
            }
        }
        if (!hasGround && foundAny) {
            to = bestAny;
            hasGround = true;
        }
    }
    ENTITY::SET_ENTITY_COORDS(ped, to, FALSE, FALSE, FALSE, FALSE, 0.f);
    if (isUnderwater && g_infBreath) {
        PED::SET_PED_MAX_TIME_UNDERWATER(ped, 9999.f);
        PED::SET_PED_MAX_TIME_IN_WATER(ped, 9999.f);
    }
    WAIT(200);
    if (!interior) interior = INTERIOR::GET_INTERIOR_FROM_ENTITY(ped);
    enterRoom(ped, interior);
    vh::invoke<void>(kLoadStop);
    STREAMING::CLEAR_FOCUS();
    WAIT(300);
    enterRoom(ped, interior);
    if (!hasGround && !isUnderwater && to.z > 50.f) {
        setSkyFloorState(true, to.z - 1.0f, to);
    }
    if (!g_freeze) {
        ENTITY::FREEZE_ENTITY_POSITION(ped, FALSE);
        TASK::CLEAR_PED_TASKS(ped, FALSE, FALSE);
    }
    g_back = from;
    g_hasBack = true;
    char t[220];
    snprintf(t, sizeof t, "Lugares Secretos: %s%s%s", p->name,
             (!hasGround && g_skyFloor) ? " [Chao Invisivel ON]" : "",
             g_freeze ? " (congelado)" : "");
    g_api->notify(g_api->context, t);
    char l[360];
    snprintf(l, sizeof l, "tp %s (%.1f %.1f %.1f) interior=%d chao=%d origem=%s(%.1f %.1f %.1f) sala=%u ipls pedidos=%d ativos=%d",
             p->name, to.x, to.y, to.z, interior, hasGround ? 1 : 0, haveOrigin ? "jogo" : "lista", origin.x, origin.y, origin.z,
             (unsigned)INTERIOR::GET_ROOM_KEY_FROM_ENTITY(ped), asked, activeIplsNear(vec(p->x, p->y, p->z), iplRadius));
    g_api->log(g_api->context, KEROSENE_LOG_INFO, l);
    g_pending = nullptr;
}
void KEROSENE_CALL reloadHereJob(void*) {
    const Ped ped = me();
    const Vector3 pos = ENTITY::GET_ENTITY_COORDS(ped, TRUE);
    int asked = requestIplsForPlace(pos, 500.f, nullptr);
    STREAMING::REQUEST_COLLISION_AT_COORD(pos);
    STREAMING::REQUEST_ADDITIONAL_COLLISION_AT_COORD(pos);
    int interior = INTERIOR::GET_INTERIOR_AT_COORDS(pos);
    if (!interior) interior = INTERIOR::GET_INTERIOR_FROM_COLLISION(pos);
    if (interior) {
        INTERIOR::PIN_INTERIOR_IN_MEMORY(interior);
        vh::invoke<void>(kDisableInterior, interior, FALSE);
        enterRoom(ped, interior);
    }
    int act = activeIplsNear(pos, 500.f);
    char t[180];
    snprintf(t, sizeof t, "Recarregado aqui: %d IPLs pedidos (%d ativos), interior=%d", asked, act, interior);
    say("%s", t);
}
uintptr_t findGameBase() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
    if (snap == INVALID_HANDLE_VALUE) return 0;
    MODULEENTRY32 me{};
    me.dwSize = sizeof me;
    uintptr_t best = 0;
    DWORD bestSz = 0;
    if (Module32First(snap, &me)) {
        do {
            if (me.modBaseSize > bestSz) { bestSz = me.modBaseSize; best = reinterpret_cast<uintptr_t>(me.modBaseAddr); }
        } while (Module32Next(snap, &me));
    }
    CloseHandle(snap);
    return bestSz > 0x5000000 ? best : 0;
}
std::vector<uint64_t> g_forcedIpls;
void KEROSENE_CALL onUnlockAllIpls(void*) {
    const uintptr_t base = findGameBase();
    if (!base) { say("Base do jogo nao encontrada"); return; }
    const uint32_t cap = *reinterpret_cast<const uint32_t*>(base + 0x9DF7928ull);
    const uint8_t* groups = *reinterpret_cast<const uint8_t* const*>(base + 0x9DF7930ull);
    if (!cap || !groups || cap > 65536) { say("Tabela IPL vazia"); return; }
    std::vector<uint64_t> toEnable;
    for (uint32_t g = 0; g < cap; g++) {
        const uint8_t* grp = groups + size_t(g) * 0x210ull;
        for (int s = 0; s < 16; s++) {
            if (grp[s] & 0x80) continue;
            const uint8_t* ent = grp + 0x10 + size_t(s) * 0x20ull;
            const uint64_t key = *reinterpret_cast<const uint64_t*>(ent);
            const uint8_t st = ent[0x18];
            if (st == 3 && key != 0) toEnable.push_back(key);
        }
    }
    for (uint64_t k : toEnable) {
        vh::invoke<void>(0x85651925A68983A5ull, k);  // REQUEST_IPL_HASH(key64)
        g_forcedIpls.push_back(k);
    }
    char msg[160];
    snprintf(msg, sizeof msg, "TODOS OS MAPAS SECRETOS LIGADOS (%zu grupos de IPL ativados)!", toEnable.size());
    say("%s", msg);
}
void KEROSENE_CALL onRestoreIpls(void*) {
    const size_t n = g_forcedIpls.size();
    for (uint64_t k : g_forcedIpls) vh::invoke<void>(0x4BFEB469A5C1A308ull, k);  // REMOVE_IPL(key64)
    g_forcedIpls.clear();
    char msg[140];
    snprintf(msg, sizeof msg, "IPLs secretos restaurados (%zu desativados)", n);
    say("%s", msg);
}
void KEROSENE_CALL onDumpIplTable(void*) {
    loadIpls();
    const uintptr_t base = findGameBase();
    if (!base) { say("IPL dump: base do jogo nao encontrada"); return; }
    // Tabela Swiss-table global de IPLs (mapeada no disassembly de 0x23D7400):
    // RVA 0x9DF7928 = capacity (u32, grupos de 16), RVA 0x9DF7930 = ponteiro dos grupos (0x210 bytes cada)
    const uint32_t cap = *reinterpret_cast<const uint32_t*>(base + 0x9DF7928ull);
    const uint8_t* groups = *reinterpret_cast<const uint8_t* const*>(base + 0x9DF7930ull);
    char hdr[160];
    snprintf(hdr, sizeof hdr, "IPL table @ base=0x%llX cap=%u groups=0x%llX",
             (unsigned long long)base, cap, (unsigned long long)reinterpret_cast<uintptr_t>(groups));
    g_api->log(g_api->context, KEROSENE_LOG_INFO, hdr);
    if (!cap || !groups || cap > 65536) { say("IPL table vazia (cap=%u)", ""); return; }
    int total = 0, active = 0, matched = 0, logged = 0;
    for (uint32_t g = 0; g < cap; g++) {
        const uint8_t* grp = groups + size_t(g) * 0x210ull;
        for (int s = 0; s < 16; s++) {
            const uint8_t tag = grp[s];
            if (tag & 0x80) continue;  // slot vazio/deletado no Swiss-table
            const uint8_t* ent = grp + 0x10 + size_t(s) * 0x20ull;
            const uint64_t key = *reinterpret_cast<const uint64_t*>(ent);
            const uint8_t st = ent[0x18];  // offset 0x28 do grupo = 0x10 + 0x18!
            total++;
            if (st != 3) active++;
            const char* foundName = nullptr;
            for (const Ipl& i : g_ipls) { if (i.key == key) { foundName = i.name.c_str(); matched++; break; } }
            if (logged < 25) {
                char row[200];
                snprintf(row, sizeof row, "  ipl[%d] key=0x%016llX state=%u name=%s",
                         logged, (unsigned long long)key, unsigned(st), foundName ? foundName : "(desconhecido)");
                g_api->log(g_api->context, KEROSENE_LOG_INFO, row);
                logged++;
            }
        }
    }
    char msg[160];
    snprintf(msg, sizeof msg, "Tabela IPL: %d entradas (%d ativas, %d no ipls.txt) - ver ViceHook.log", total, active, matched);
    say("%s", msg);
}
void KEROSENE_CALL onReloadHere(void*) { g_api->post_job(g_api->context, "Recarregar IPLs", reloadHereJob, nullptr); }
void KEROSENE_CALL onSkyFloor(void*, int32_t v) {
    const Vector3 pos = ENTITY::GET_ENTITY_COORDS(me(), TRUE);
    setSkyFloorState(v != 0, pos.z - 1.0f, pos);
    say(g_skyFloor ? "Chao Invisivel LIGADO (altura atual)" : "Chao Invisivel DESLIGADO");
}
void KEROSENE_CALL onPinFloorFeet(void*) {
    const Vector3 pos = ENTITY::GET_ENTITY_COORDS(me(), TRUE);
    setSkyFloorState(true, pos.z - 1.0f, pos);
    char t[120];
    snprintf(t, sizeof t, "Chao Invisivel fixado em Z = %.1f m", g_skyFloorZ);
    say("%s", t);
}
void KEROSENE_CALL onFloorStep(void* user) {
    const float delta = static_cast<float>(reinterpret_cast<intptr_t>(user));
    const Vector3 pos = ENTITY::GET_ENTITY_COORDS(me(), TRUE);
    setSkyFloorState(true, g_skyFloorZ + delta, pos);
    char t[120];
    snprintf(t, sizeof t, "Chao Invisivel: Z = %.1f m", g_skyFloorZ);
    say("%s", t);
}
void KEROSENE_CALL onPlace(void* user) {
    if (g_pending) { say("Lugares Secretos: espere o teleporte anterior terminar"); return; }
    g_pending = static_cast<const Place*>(user);
    g_api->post_job(g_api->context, "Teleporte secreto", teleportJob, nullptr);
}
void KEROSENE_CALL backJob(void*) {
    const Ped ped = me();
    g_skyFloor = false;
    g_pinnedInterior = 0;
    g_pinnedRoom = 0;
    ENTITY::FREEZE_ENTITY_POSITION(ped, TRUE);
    INTERIOR::CLEAR_ROOM_FOR_ENTITY(ped);
    ENTITY::SET_ENTITY_COORDS(ped, g_back, FALSE, FALSE, FALSE, FALSE, 0.f);
    STREAMING::NEW_LOAD_SCENE_START_SPHERE(g_back, 80.f, 0);
    for (int i = 0; i < 60 && !STREAMING::IS_LOAD_SCENE_LOADED(); i++) WAIT(100);
    STREAMING::NEW_LOAD_SCENE_STOP();
    ENTITY::SET_ENTITY_COORDS(ped, g_back, FALSE, FALSE, FALSE, FALSE, 0.f);
    ENTITY::FREEZE_ENTITY_POSITION(ped, FALSE);
    g_hasBack = false;
    say("Lugares Secretos: voltou para onde estava");
}
void KEROSENE_CALL onBack(void*) {
    if (!g_hasBack) { say("Lugares Secretos: nenhum teleporte para desfazer"); return; }
    g_api->post_job(g_api->context, "Voltar", backJob, nullptr);
}
void KEROSENE_CALL onUnfreeze(void*) {
    const Ped ped = me();
    setSkyFloorState(false);
    ENTITY::FREEZE_ENTITY_POSITION(ped, FALSE);
    TASK::CLEAR_PED_TASKS_IMMEDIATELY(ped, FALSE, FALSE);
    say("Lugares Secretos: descongelado e solto");
}
void KEROSENE_CALL onInfBreath(void*, int32_t v) {
    g_infBreath = v != 0;
    const Ped ped = me();
    if (ped.valid() && ENTITY::DOES_ENTITY_EXIST(ped)) {
        PED::SET_PED_MAX_TIME_UNDERWATER(ped, g_infBreath ? 9999.f : 15.f);
        PED::SET_PED_MAX_TIME_IN_WATER(ped, g_infBreath ? 9999.f : 30.f);
    }
    say(g_infBreath ? "Folego Infinito LIGADO" : "Folego Infinito DESLIGADO");
}
void KEROSENE_CALL onFreeze(void*, int32_t v) { g_freeze = v != 0; }
void KEROSENE_CALL onInside(void*, int32_t v) { g_enterInside = v != 0; }
void KEROSENE_CALL onZ(void*, int32_t v) { g_zAdjust = float(v); }

// ---- objetos ---------------------------------------------------------------------------------------------------
struct Prop { const char* label; const char* model; const char* desc; };
const Prop kProps[] = {
    // Aliens e OVNI (todos sao props de verdade do jogo; pecas de mapa e de cutscene nao podem ser criadas soltas)
    {"Maquina De Clonar", "prop_am_ld_cloner_01a", "A maquina de clones do jogo."},
    {"Ninho De Ovos Alien", "prop_am_ld_mission_ufo_egg_nest_01a", "O ninho de ovos da missao dos aliens."},
    {"Ovo Alien", "prop_am_ld_mission_ufo_egg_02a", nullptr},
    {"Tentaculo Alien", "prop_am_ld_mission_ufo_tentacle_01a", nullptr},
    {"Tanque Alien", "prop_am_ld_mission_ufo_tank_01a", nullptr},
    {"Painel Do OVNI 1", "prop_am_ld_mission_ufo_dash_01a", nullptr},
    {"Painel Do OVNI 2", "prop_am_ld_mission_ufo_dash_02a", nullptr},
    {"Painel Do OVNI 3", "prop_am_ld_mission_ufo_dash_03a", nullptr},
    {"Painel Do OVNI 4", "prop_am_ld_mission_ufo_dash_04a", nullptr},
    {"Controle Da Porta Do OVNI", "prop_am_ld_mission_ufo_door_control_01a", nullptr},
    {"Sol Nuclear Alien", "prop_am_ld_mission_ufo_nuclear_sun_01a", nullptr},
    {"Sol Da Abducao", "prop_am_ld_mission_ufo_abduction_sun_01a", nullptr},
    {"Galao De Leite Alien 1", "prop_am_ld_mission_ufo_milk_canister_01a", nullptr},
    {"Galao De Leite Alien 2", "prop_am_ld_mission_ufo_milk_canister_01b", nullptr},
    {"Recipiente De Leite Alien", "prop_am_mission_ufo_milk_recepticle_01a", nullptr},
    {"Silhueta De Alien", "prop_am_ld_ufo_alien_silhouette_01a", nullptr},
    {"Alvo Alien 1", "prop_am_target_alien_01a", nullptr},
    {"Alvo Alien 2", "prop_am_target_alien_02a", nullptr},
    {"Meteorito Alien", "prop_am_collect_meteorite_alien_01a", nullptr},
    {"Caneca Alien", "prop_am_cup_mug_alien_01a", nullptr},
    {"Anel De Luz Do OVNI", "prop_am_light_ufo_01a", nullptr},
    {"Bola De Cristal Alien 1", "prop_am_ld_ufo_crystal_ball_01a", nullptr},
    {"Bola De Cristal Alien 2", "prop_am_ld_ufo_crystal_ball_02a", nullptr},
    {"Planeta 1", "prop_am_ld_ufo_planet_01", nullptr},
    {"Planeta 2", "prop_am_ld_ufo_planet_02", nullptr},
    {"Planeta 3", "prop_am_ld_ufo_planet_03", nullptr},
    {"Planeta 4", "prop_am_ld_ufo_planet_04", nullptr},
    {"Planeta 5", "prop_am_ld_ufo_planet_05", nullptr},
    {"Planeta 6", "prop_am_ld_ufo_planet_06", nullptr},
    {"Planeta 7", "prop_am_ld_ufo_planet_07", nullptr},
    {"Planeta 8", "prop_am_ld_ufo_planet_08", nullptr},
    // outras raridades
    {"Ovo De Pascoa (Easter Egg)", "prop_am_ld_easter_egg_01a", nullptr},
    {"Ovo De Dodo", "prop_am_ld_mission_dodo_egg_01a", "Ovo do passaro dodo, extinto."},
    {"Caveira Da Cobertura", "prop_am_ld_bil_pent_b_skull_01a", nullptr},
    {"Tesouro", "prop_am_ld_treasure_debris_01a", nullptr},
    {"Trofeu Mo Money 1", "prop_am_ld_trophy_momoney_01a", nullptr},
    {"Trofeu Mo Money 2", "prop_am_ld_trophy_momoney_02a", nullptr},
    {"Mascara De Assalto 1", "prop_am_ld_bank_mask_01a", nullptr},
    {"Mascara De Assalto 2", "prop_am_ld_bank_mask_02a", nullptr},
    {"Estatua Do Soldado", "prop_am_bk04_statue_soldier_01a", nullptr},
    {"Estatua Do Leao", "prop_am_ld_statue_lion_bk04_01a", nullptr},
    {"Tanque De Laboratorio", "prop_am_ld_syccook_labvat_01a", nullptr},
    {"Foguete De Fogos", "prop_am_ld_firework_rocket_01a", nullptr},
    {"Mandibula De Tubarao", "prop_am_shark_jaw_01a", nullptr},
    {"Frisbee (Disco Voador, kkk)", "prop_am_flying_disc_01a", nullptr},
};

std::vector<Object> g_spawned;
float g_distance = 6.f;
char g_pendingModel[KEROSENE_MAX_TEXT + 1];
bool g_spawnBusy = false;

void KEROSENE_CALL spawnJob(void*) {
    const Ped ped = me();
    const Vector3 at = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(ped, vec(0.f, g_distance, 0.f));
    Object obj{};
    const uint64_t key = modelKey(g_pendingModel);
    char l[220];
    if (spawnObject(key, at, &obj) && obj.valid()) {
        ENTITY::SET_ENTITY_HEADING(obj, ENTITY::GET_ENTITY_HEADING(ped));
        OBJECT::PLACE_OBJECT_ON_GROUND_PROPERLY(obj, FALSE, FALSE);
        ENTITY::FREEZE_ENTITY_POSITION(obj, TRUE);
        g_spawned.push_back(obj);
        say("Lugares Secretos: criado %s", g_pendingModel);
        snprintf(l, sizeof l, "spawn ok %s key=0x%016llX", g_pendingModel, (unsigned long long)key);
    } else {
        say("Lugares Secretos: o jogo nao criou %s (ver ViceHook.log)", g_pendingModel);
        snprintf(l, sizeof l, "spawn falhou %s key=0x%016llX", g_pendingModel, (unsigned long long)key);
    }
    g_api->log(g_api->context, KEROSENE_LOG_INFO, l);
    g_spawnBusy = false;
}
void startSpawn(const char* model) {
    if (g_spawnBusy) { say("Lugares Secretos: espere o objeto anterior aparecer"); return; }
    snprintf(g_pendingModel, sizeof g_pendingModel, "%s", model);
    g_spawnBusy = true;
    if (g_api->post_job(g_api->context, "Criar objeto", spawnJob, nullptr) != KEROSENE_OK) g_spawnBusy = false;
}
void KEROSENE_CALL onProp(void* user) { startSpawn(static_cast<const Prop*>(user)->model); }
void KEROSENE_CALL onModelText(void*, const char* text) {
    if (text && *text) startSpawn(text);
}
void KEROSENE_CALL onDistance(void*, int32_t v) { g_distance = float(v); }
void KEROSENE_CALL onDeleteAll(void*) {
    int n = 0;
    for (Object& o : g_spawned) {
        if (ENTITY::DOES_ENTITY_EXIST(o)) {
            ENTITY::SET_ENTITY_AS_MISSION_ENTITY(o, TRUE, TRUE);
            alignas(16) Object cell = o;
            ENTITY::DELETE_ENTITY(Any(reinterpret_cast<uintptr_t>(&cell)));
            n++;
        }
    }
    g_spawned.clear();
    char t[96];
    snprintf(t, sizeof t, "Lugares Secretos: %d objeto(s) apagado(s)", n);
    g_api->notify(g_api->context, t);
}
void KEROSENE_CALL onEffectsOff(void*, const KeroEventV1*) {
    g_skyFloor = false;
    g_pinnedInterior = 0;
    g_pinnedRoom = 0;
    onDeleteAll(nullptr);
}
void KEROSENE_CALL showCount(void*, char* out, uint32_t cap) { snprintf(out, cap, "%d", int(g_spawned.size())); }
void KEROSENE_CALL showPos(void*, char* out, uint32_t cap) {
    const Vector3 p = ENTITY::GET_ENTITY_COORDS(me(), TRUE);
    snprintf(out, cap, "%.1f, %.1f, %.1f", p.x, p.y, p.z);
}
}  // namespace

extern "C" {
KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out) {
    out->abi_major = KEROSENE_ADDON_ABI_MAJOR;
    out->abi_minor = KEROSENE_ADDON_ABI_MINOR;
    snprintf(out->id, sizeof out->id, "meumod.lugaressecretos");
    snprintf(out->name, sizeof out->name, "Lugares Secretos");
    snprintf(out->version, sizeof out->version, "2.8");
    return KEROSENE_OK;
}

KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api) {
    if (api->abi_major != KEROSENE_ADDON_ABI_MAJOR) return KEROSENE_UNSUPPORTED_ABI;
    g_api = api;
    void* c = api->context;
    char line[96];
    snprintf(line, sizeof line, "selftest modelKey(player_story000_00)=0x%016llX (esperado 0x6B13B6B43F959856)",
             (unsigned long long)modelKey("player_story000_00"));
    api->log(c, KEROSENE_LOG_INFO, line);

    const KeroMenu page = api->menu_create(c, "Lugares Secretos");

    const KeroMenu aliens = api->menu_create(c, "Aliens E OVNI");
    api->add_link(c, page, "Aliens E OVNI", "Interior do OVNI, laboratorio dos aliens e mais.", aliens);
    for (const Place& p : kAliens) api->add_action(c, aliens, p.name, p.desc, onPlace, const_cast<Place*>(&p));

    const KeroMenu bunkers = api->menu_create(c, "Bunkers E Presidente");
    api->add_link(c, page, "Bunkers E Presidente", "Bunker do presidente, escritorio do presidente, base militar, black site e bunkers secretos.", bunkers);
    for (const Place& p : kBunkers) api->add_action(c, bunkers, p.name, p.desc, onPlace, const_cast<Place*>(&p));

    const KeroMenu key = api->menu_create(c, "Locais Da Historia");
    api->add_link(c, page, "Locais Da Historia", "Casa do Jason, barco do Raul (golpes), esconderijos, academias, Ocean Beach.", key);
    for (const Place& p : kKey) api->add_action(c, key, p.name, p.desc, onPlace, const_cast<Place*>(&p));

    const KeroMenu maps = api->menu_create(c, "Mapas Escondidos");
    api->add_link(c, page, "Mapas Escondidos", "Freedom City (a 'Liberty City' do jogo) e outras fases fora do mapa.", maps);
    for (const Place& p : kMaps) api->add_action(c, maps, p.name, p.desc, onPlace, const_cast<Place*>(&p));

    const KeroMenu caves = api->menu_create(c, "Cavernas, Minas E Tuneis");
    api->add_link(c, page, "Cavernas, Minas E Tuneis", "Minas abandonadas, cavernas subterraneas, grutas e tuneis secretos.", caves);
    for (const Place& p : kCaves) api->add_action(c, caves, p.name, p.desc, onPlace, const_cast<Place*>(&p));

    const KeroMenu tele = api->menu_create(c, "Telenovela E Cobertura");
    api->add_link(c, page, "Telenovela E Cobertura", "Cobertura do bilionario (190 m), apto do Jason (252 m) e cenarios secretos no ceu.", tele);
    for (const Place& p : kTelenovela) api->add_action(c, tele, p.name, p.desc, onPlace, const_cast<Place*>(&p));

    const KeroMenu myst = api->menu_create(c, "Misterios E Locais Raros");
    api->add_link(c, page, "Misterios E Locais Raros", "Labs do pantano e queimados, prisao, torre de vigia, easter eggs e cruzeiro.", myst);
    for (const Place& p : kMysteries) api->add_action(c, myst, p.name, p.desc, onPlace, const_cast<Place*>(&p));

    const KeroMenu hidden = api->menu_create(c, "Interiores Escondidos");
    api->add_link(c, page, "Interiores Escondidos", "Lugares fora do mapa, no ceu, embaixo da terra ou sem nome.", hidden);
    for (const Place& p : kHidden) api->add_action(c, hidden, p.name, p.desc, onPlace, const_cast<Place*>(&p));

    const KeroMenu underwater = api->menu_create(c, "Fundo Do Mar (Subaquatico)");
    api->add_link(c, page, "Fundo Do Mar (Subaquatico)", "Naufragios, navio do tesouro, labs subaquaticos, plataforma e fossa abissal (spawna um pouco acima).", underwater);
    const KeroItem br = api->add_toggle(c, underwater, "Folego Infinito Debaixo D'Agua", "Impede afogamento enquanto voce explora o fundo do mar.", 1, onInfBreath, nullptr);
    api->item_set_saved(c, br, 1);
    api->add_header(c, underwater, "Lugares No Fundo Do Mar");
    for (const Place& p : kUnderwater) api->add_action(c, underwater, p.name, p.desc, onPlace, const_cast<Place*>(&p));

    const KeroMenu props = api->menu_create(c, "Trazer Objetos Raros");
    api->add_link(c, page, "Trazer Objetos Raros", "Cria objetos raros do jogo na sua frente.", props);
    const KeroItem dist = api->add_int(c, props, "Distancia", "Quantos metros na sua frente.", 6, 2, 60, 1, "%d m", onDistance, nullptr);
    api->item_set_saved(c, dist, 1);
    for (const Prop& p : kProps) api->add_action(c, props, p.label, p.desc ? p.desc : p.model, onProp, const_cast<Prop*>(&p));
    api->add_text_input(c, props, "Qualquer Modelo Pelo Nome", "Digite o nome de um modelo do jogo (ex.: prop_am_ld_ufo_planet_01).",
                        "Nome do modelo", "", onModelText, nullptr);
    api->add_action(c, props, "Apagar Objetos Criados", "Apaga tudo que este addon criou.", onDeleteAll, nullptr);
    api->add_info(c, props, "Objetos Criados", nullptr, showCount, nullptr);

    api->add_header(c, page, "Teleporte E Renderizacao");
    api->add_action(c, page, ">> LIGAR TODOS OS MAPAS SECRETOS <<", "Ativa todos os 1.250 grupos de IPL escondidos direto da tabela da engine (Freedom City, OVNI, Malibu...).", onUnlockAllIpls, nullptr);
    api->add_action(c, page, "Desligar Mapas Secretos (Restaurar)", "Desativa os grupos de IPL que foram ligados acima.", onRestoreIpls, nullptr);
    api->add_action(c, page, "Recarregar IPLs E Interior Aqui", "Forca o carregamento de todos os IPLs, colisao e sala na sua posicao atual.", onReloadHere, nullptr);
    api->add_action(c, page, "Diagnosticar Tabela IPL (Log)", "Le a tabela real de IPLs da memoria do jogo (0x9DF7928) e grava no ViceHook.log.", onDumpIplTable, nullptr);
    api->add_action(c, page, "Voltar Para Onde Eu Estava", "Desfaz o ultimo teleporte e desliga o chao invisivel.", onBack, nullptr);
    g_skyFloorItem = api->add_toggle(c, page, "Chao Invisivel (Andar No Ceu)", "Automatico quando nao ha chao real; desliga sozinho ao sair do lugar ou achar chao.", 0, onSkyFloor, nullptr);
    api->add_action(c, page, "Fixar Chao Nos Meus Pes", "Define a altura do chao invisivel exatamente onde voce esta agora.", onPinFloorFeet, nullptr);
    api->add_action(c, page, "Subir Chao (+1 m)", "Sobe o chao invisivel 1 metro.", onFloorStep, reinterpret_cast<void*>(intptr_t(1)));
    api->add_action(c, page, "Descer Chao (-1 m)", "Desce o chao invisivel 1 metro.", onFloorStep, reinterpret_cast<void*>(intptr_t(-1)));
    const KeroItem fr = api->add_toggle(c, page, "Congelar Ao Chegar", "Continua parado depois de chegar (o carregamento ja e feito parado).", 0, onFreeze, nullptr);
    api->item_set_saved(c, fr, 1);
    api->add_action(c, page, "Descongelar", "Solta o personagem.", onUnfreeze, nullptr);
    api->add_toggle(c, page, "Entrar Direto No Interior", "Vai para o centro real (_milo_) do interior.", 1, onInside, nullptr);
    api->add_int(c, page, "Ajuste De Altura", "Somado a altura do teleporte (se chegar dentro da parede ou do chao).", 0, -30, 30, 1, "%+d m", onZ, nullptr);
    api->add_info(c, page, "Minha Posicao", nullptr, showPos, nullptr);

    api->register_tick(c, onTick, nullptr);
    if (KEROSENE_API_HAS(api, subscribe)) api->subscribe(c, KEROSENE_EVENT_EFFECTS_OFF, onEffectsOff, nullptr);
    return KEROSENE_OK;
}

KEROSENE_EXPORT void KEROSENE_CALL kerosene_addon_shutdown(void) {}
}
