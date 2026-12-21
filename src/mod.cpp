#ifndef NULL
#define NULL nullptr
#endif

#include "mods/service.hpp"
#include "mods/svc/hook.hpp"
#include "mods/svc/log.h"

#include "d/actor/d_a_player.h"
#include "d/d_attention.h"
#include "d/d_com_inf_game.h"
#include "d/d_item_data.h"
#include "d/d_meter2.h"
#include "f_op/f_op_actor_mng.h"
#include "m_Do/m_Do_ext.h"
#include "m_Do/m_Do_lib.h"

DEFINE_MOD();

IMPORT_SERVICE(LogService, svc_log);
IMPORT_SERVICE(HookService, svc_hook);

DEFINE_HOOK(&dAttention_c::Draw, AttDraw);
DEFINE_HOOK(&dMeter2_c::draw, MeterDraw);

static s16 s_triAngle = 0;

// Dibuja los 3 triángulos en coordenadas 2D de pantalla (encima de todo el HUD)
static void drawClawshotTriangles2D(f32 centerX, f32 centerY, bool isEnemy, bool isAiming) {
    s_triAngle += 512;

    GXColor triColor;
    if (isEnemy) {
        triColor = { 255, 45, 35, 245 };    // Rojo para enemigos
    } else if (isAiming) {
        triColor = { 255, 200, 20, 245 };   // Amarillo para mira de Arco/Resortera
    } else {
        triColor = { 40, 210, 255, 245 };   // Azul celeste para NPCs / objetos
    }

    const f32 radius = 22.0f + 3.5f * cM_ssin(s_triAngle * 2);
    const f32 triSize = 13.0f;

    // Configurar proyección ortográfica 2D estándar del juego (608x448)
    Mtx44 ortho;
    C_MTXOrtho(ortho, 0.0f, 448.0f, 0.0f, 608.0f, -1.0f, 1.0f);
    GXSetProjection(ortho, GX_ORTHOGRAPHIC);

    Mtx identity;
    MTXIdentity(identity);
    GXLoadPosMtxImm(identity, GX_PNMTX0);
    GXSetCurrentMtx(GX_PNMTX0);

    GXClearVtxDesc();
    GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
    GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
    GXSetNumChans(1);
    GXSetChanCtrl(GX_COLOR0A0, GX_DISABLE, GX_SRC_REG, GX_SRC_REG, 0, GX_DF_NONE, GX_AF_NONE);
    GXSetChanMatColor(GX_COLOR0A0, triColor);
    GXSetNumTexGens(0);
    GXSetNumTevStages(1);
    GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR0A0);
    GXSetTevOp(GX_TEVSTAGE0, GX_PASSCLR);
    GXSetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
    GXSetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
    GXSetCullMode(GX_CULL_NONE);

    for (int i = 0; i < 3; i++) {
        const s16 angle = static_cast<s16>(s_triAngle + (i * 21845));
        const f32 cosA = cM_scos(angle);
        const f32 sinA = cM_ssin(angle);

        const f32 tipX = centerX + cosA * radius;
        const f32 tipY = centerY + sinA * radius;

        const f32 baseDist = radius + triSize;
        const f32 perpX = -sinA * (triSize * 0.65f);
        const f32 perpY =  cosA * (triSize * 0.65f);

        const f32 b1X = centerX + cosA * baseDist + perpX;
        const f32 b1Y = centerY + sinA * baseDist + perpY;
        const f32 b2X = centerX + cosA * baseDist - perpX;
        const f32 b2Y = centerY + sinA * baseDist - perpY;

        GXBegin(GX_TRIANGLES, GX_VTXFMT0, 3);
        GXPosition3f32(tipX, tipY, 0.0f);
        GXPosition3f32(b1X, b1Y, 0.0f);
        GXPosition3f32(b2X, b2Y, 0.0f);
        GXEnd();
    }
}

// 1. Oculta la flecha normal del juego cuando estamos apuntando con Z/L
static HookAction onAttentionDrawPre(ModContext*, void* args, void*, void*) {
    dAttention_c* att = mods::arg<dAttention_c*>(args, 0);
    if (att != nullptr && att->LockonTruth()) {
        return HOOK_SKIP_ORIGINAL;
    }
    return HOOK_CONTINUE;
}

// 2. Dibuja los 3 triángulos encima del HUD en pantalla
static void onMeterDrawPost(ModContext*, void*, void*, void*) {
    dAttention_c* att = dComIfGp_getAttention();
    daPy_py_c* player = daPy_getPlayerActorClass();
    if (att == nullptr || player == nullptr) return;

    // Caso A: Apuntando con Z/L a un objetivo
    if (att->LockonTruth()) {
        fopAc_ac_c* target = att->LockonTarget(0);
        if (target != nullptr) {
            const bool isEnemy = (fopAcM_IsActor(target) && target->group == fopAc_ENEMY_e);
            Vec screenPos;
            mDoLib_project(&target->attention_info.position, &screenPos);
            if (screenPos.z > 0.0f) {
                drawClawshotTriangles2D(screenPos.x, screenPos.y, isEnemy, false);
            }
        }
    }

    // Caso B: Apuntando en primera persona con Arco o Resortera (centro exacto de pantalla)
    if (dComIfGp_checkPlayerStatus0(0, 0x00002000)) {
        bool aimingAtEnemy = false;
        if (att->LockonTruth()) {
            fopAc_ac_c* t = att->LockonTarget(0);
            aimingAtEnemy = (t != nullptr && fopAcM_IsActor(t) && t->group == fopAc_ENEMY_e);
        }
        drawClawshotTriangles2D(304.0f, 224.0f, aimingAtEnemy, true);
    }
}

extern "C" {

MOD_EXPORT ModResult mod_initialize(ModError*) {
    if (mods::hook::add_pre<AttDraw>(onAttentionDrawPre) != MOD_OK) {
        svc_log->error(mod_ctx, "Error hook dAttention_c::Draw");
        return MOD_ERROR;
    }
    if (mods::hook::add_post<MeterDraw>(onMeterDrawPost) != MOD_OK) {
        svc_log->error(mod_ctx, "Error hook dMeter2_c::draw");
        return MOD_ERROR;
    }
    svc_log->info(mod_ctx, "Clawshot Reticle 2D HUD active");
    return MOD_OK;
}

MOD_EXPORT ModResult mod_update(ModError*) {
    return MOD_OK;
}

MOD_EXPORT ModResult mod_shutdown(ModError*) {
    mods::hook::uninstall<AttDraw>();
    mods::hook::uninstall<MeterDraw>();
    return MOD_OK;
}

}
