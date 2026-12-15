#include "mods/service.hpp"
#include "mods/svc/log.h"

#include "d/actor/d_a_alink.h"
#include "d/actor/d_a_player.h"
#include "d/d_attention.h"
#include "d/d_com_inf_game.h"
#include "d/d_kankyo.h"
#include "d/d_procname.h"
#include "f_op/f_op_actor_mng.h"
#include "m_Do/m_Do_audio.h"
#include "Z2AudioLib/Z2SeMgr.h"

#include <cmath>

DEFINE_MOD();

IMPORT_SERVICE(LogService, svc_log);

static fpc_ProcID s_naviProcId = fpcM_ERROR_PROCESS_ID_e;
static f32 s_orbitAngle = 0.0f;
static f32 s_swayPhase = 0.0f;
static f32 s_bobPhase = 1.5f;
static bool s_prevLocked = false;

extern "C" {

MOD_EXPORT ModResult mod_initialize(ModError*) {
    mods::log::info("Navi Companion initialized");
    return MOD_OK;
}

MOD_EXPORT ModResult mod_update(ModError*) {
    daPy_py_c* player = daPy_getPlayerActorClass();
    if (player == nullptr) {
        s_naviProcId = fpcM_ERROR_PROCESS_ID_e;
        return MOD_OK;
    }

    // Buscar o crear el hada oficial del juego como Navi
    fopAc_ac_c* navi = nullptr;
    if (s_naviProcId != fpcM_ERROR_PROCESS_ID_e) {
        navi = fopAcM_SearchByID(s_naviProcId);
    }

    if (navi == nullptr) {
        cXyz spawnPos(player->current.pos.x, player->current.pos.y + 150.0f, player->current.pos.z);
        s_naviProcId = fopAcM_create(PROC_Obj_Yousei, 0xFFFF0000, &spawnPos, fopAcM_GetRoomNo(player), nullptr, nullptr, -1);
        return MOD_OK;
    }

    // Evitar que Navi desaparezca o se aleje por su IA original
    navi->attention_info.flags = 0;

    dAttention_c* att = dComIfGp_getAttention();
    const bool locked = (att != nullptr && att->LockonTruth());
    fopAc_ac_c* target = locked ? att->LockonTarget(0) : nullptr;

    // Sonido de Navi al apuntar con Z/L (compatible con GZ2P01)
    if (locked && !s_prevLocked) {
        mDoAud_seStart(Z2SE_FAIRY_S_FLY_RTT, &navi->current.pos, 0, dComIfGp_getReverb(fopAcM_GetRoomNo(navi)));
    }
    s_prevLocked = locked;

    // Movimiento suave de vuelo (orbitando al objetivo o siguiendo a Link)
    constexpr f32 k_pi = 3.14159265f;
    cXyz goalPos;

    if (locked && target != nullptr) {
        s_orbitAngle += 0.07f;
        if (s_orbitAngle > 2.0f * k_pi) s_orbitAngle -= 2.0f * k_pi;

        goalPos.set(
            target->current.pos.x + 55.0f * std::sin(s_orbitAngle),
            target->current.pos.y + 100.0f,
            target->current.pos.z + 55.0f * std::cos(s_orbitAngle)
        );
    } else {
        const f32 behindRad = (player->current.angle.y * (k_pi / 32768.0f)) + k_pi;
        const f32 sinB = std::sin(behindRad);
        const f32 cosB = std::cos(behindRad);

        s_swayPhase += 0.025f;
        if (s_swayPhase > 2.0f * k_pi) s_swayPhase -= 2.0f * k_pi;
        const f32 sway = 65.0f * std::sin(s_swayPhase);

        s_bobPhase += 0.035f;
        if (s_bobPhase > 2.0f * k_pi) s_bobPhase -= 2.0f * k_pi;
        const f32 bob = 25.0f * std::sin(s_bobPhase);

        daAlink_c* alink = daAlink_getAlinkActorClass();
        const f32 heightOffset = (alink != nullptr && alink->checkReinRide()) ? 85.0f : 155.0f;

        goalPos.set(
            player->current.pos.x + 30.0f * sinB + sway * cosB,
            player->current.pos.y + heightOffset + bob,
            player->current.pos.z + 30.0f * cosB - sway * sinB
        );
    }

    navi->current.pos.x += (goalPos.x - navi->current.pos.x) * 0.14f;
    navi->current.pos.y += (goalPos.y - navi->current.pos.y) * 0.14f;
    navi->current.pos.z += (goalPos.z - navi->current.pos.z) * 0.14f;
    navi->old.pos = navi->current.pos;
    navi->speedF = 0.0f;
    navi->speed.set(0.0f, 0.0f, 0.0f);

    // Iluminación dinámica azul de Navi (cuevas y noche)
    if (dKy_Indoor_check() || dKy_daynight_check()) {
        GXColor naviLight = { 0, 140, 255, 255 };
        const f32 intensity = dKy_Indoor_check() ? 1.1f : 0.6f;
        dKy_WolfEyeLight_set(&navi->current.pos, 0.0f, 0.0f, 55.0f, &naviLight, intensity, 0, 3);
    }

    return MOD_OK;
}

MOD_EXPORT ModResult mod_shutdown(ModError*) {
    if (s_naviProcId != fpcM_ERROR_PROCESS_ID_e) {
        fopAc_ac_c* navi = fopAcM_SearchByID(s_naviProcId);
        if (navi != nullptr) {
            fopAcM_delete(navi);
        }
        s_naviProcId = fpcM_ERROR_PROCESS_ID_e;
    }
    return MOD_OK;
}

}
