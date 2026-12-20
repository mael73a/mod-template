#include "mods/service.hpp"
#include "mods/svc/hook.h"
#include "mods/svc/log.h"

#include "d/actor/d_a_alink.h"
#include "d/actor/d_a_player.h"
#include "d/d_attention.h"
#include "d/d_com_inf_game.h"
#include "d/d_item_data.h"
#include "f_op/f_op_actor_mng.h"
#include "JSystem/J3DGraphBase/J3DDrawBuffer.h"
#include "m_Do/m_Do_ext.h"
#include "m_Do/m_Do_mtx.h"

#include <cmath>

DEFINE_MOD();

IMPORT_SERVICE(LogService, svc_log);
IMPORT_SERVICE(HookService, svc_hook);

static f32 s_triAngle = 0.0f;

// Dibuja los 3 triángulos estilo Zarpa alrededor del objetivo fijado con Z/L
static void drawClawshotTriangles(const cXyz& targetPos, bool isEnemy, bool isHookable) {
    s_triAngle += 0.05f;
    if (s_triAngle > 6.2831853f) s_triAngle -= 6.2831853f;

    // Color dinámico: Rojo/Naranja para enemigos, Azul/Verde para NPCs/objetos
    GXColor triColor;
    if (isEnemy) {
        triColor = { 255, 45, 35, 230 };
    } else if (isHookable) {
        triColor = { 255, 200, 20, 230 };
    } else {
        triColor = { 40, 210, 255, 230 };
    }

    // Proyectar los 3 triángulos apuntando hacia el centro del objetivo (120 grados entre sí)
    const f32 radius = 26.0f + 4.0f * std::sin(s_triAngle * 2.0f);
    const f32 triSize = 14.0f;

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

    // Matriz orientada hacia la cámara
    Mtx viewMtx;
    MTXCopy(j3dSys.getViewMtx(), viewMtx);
    Mtx invRot;
    MTXIdentity(invRot);
    invRot[0][0] = viewMtx[0][0]; invRot[0][1] = viewMtx[1][0]; invRot[0][2] = viewMtx[2][0];
    invRot[1][0] = viewMtx[0][1]; invRot[1][1] = viewMtx[1][1]; invRot[1][2] = viewMtx[2][1];
    invRot[2][0] = viewMtx[0][2]; invRot[2][1] = viewMtx[1][2]; invRot[2][2] = viewMtx[2][2];

    Mtx transMtx, finalMtx;
    MTXTrans(transMtx, targetPos.x, targetPos.y, targetPos.z);
    MTXConcat(transMtx, invRot, finalMtx);
    GXLoadPosMtxImm(finalMtx, GX_PNMTX0);

    for (int i = 0; i < 3; i++) {
        const f32 angle = s_triAngle + (i * 2.0943951f); // 120 grados
        const f32 cosA = std::cos(angle);
        const f32 sinA = std::sin(angle);

        // Punta interior mirando al centro
        const f32 tipX = cosA * radius;
        const f32 tipY = sinA * radius;

        // Base exterior del triángulo
        const f32 baseDist = radius + triSize;
        const f32 perpX = -sinA * (triSize * 0.65f);
        const f32 perpY =  cosA * (triSize * 0.65f);

        const f32 b1X = cosA * baseDist + perpX;
        const f32 b1Y = sinA * baseDist + perpY;
        const f32 b2X = cosA * baseDist - perpX;
        const f32 b2Y = sinA * baseDist - perpY;

        GXBegin(GX_TRIANGLES, GX_VTXFMT0, 3);
        GXPosition3f32(tipX, tipY, 0.0f);
        GXPosition3f32(b1X, b1Y, 0.0f);
        GXPosition3f32(b2X, b2Y, 0.0f);
        GXEnd();
    }

    GXSetZMode(GX_TRUE, GX_LEQUAL, GX_TRUE);
}

extern "C" {

MOD_EXPORT ModResult mod_initialize(ModError*) {
    svc_log->info(mod_ctx, "Clawshot Reticle & Aim initialized");
    return MOD_OK;
}

MOD_EXPORT ModResult mod_update(ModError*) {
    daAlink_c* alink = daAlink_getAlinkActorClass();
    dAttention_c* att = dComIfGp_getAttention();
    if (alink == nullptr || att == nullptr) {
        return MOD_OK;
    }

    // 1. Detectar objetivo fijado con Z/L
    if (att->LockonTruth()) {
        fopAc_ac_c* target = att->LockonTarget(0);
        if (target != nullptr) {
            const bool isEnemy = (fopAcM_IsActor(target) && target->group == fopAc_ENEMY_e);
            cXyz center = target->attention_info.position;
            drawClawshotTriangles(center, isEnemy, false);
        }
    }

    // 2. Activar mira del Zarpa al apuntar en primera persona con Arco o Tirachinas
    const u8 equipItem = alink->getSelectItemNo();
    const bool isBowOrSlingshot = (equipItem == dItemNo_BOW_e || equipItem == dItemNo_PACHINKO_e);
    if (isBowOrSlingshot && alink->checkSubjectMode()) {
        // Proyectar retícula en el centro de mira de Link
        const f32 yawRad = alink->shape_angle.y * (3.14159265f / 32768.0f);
        const f32 pitchRad = alink->mBodyAngle.x * (3.14159265f / 32768.0f);
        const f32 dist = 400.0f;

        cXyz aimPos(
            alink->current.pos.x + std::sin(yawRad) * std::cos(pitchRad) * dist,
            alink->current.pos.y + 135.0f - std::sin(pitchRad) * dist,
            alink->current.pos.z + std::cos(yawRad) * std::cos(pitchRad) * dist
        );

        bool aimingAtEnemy = false;
        if (att->LockonTruth()) {
            fopAc_ac_c* t = att->LockonTarget(0);
            aimingAtEnemy = (t != nullptr && fopAcM_IsActor(t) && t->group == fopAc_ENEMY_e);
        }

        drawClawshotTriangles(aimPos, aimingAtEnemy, true);
    }

    return MOD_OK;
}

MOD_EXPORT ModResult mod_shutdown(ModError*) {
    return MOD_OK;
}

}
