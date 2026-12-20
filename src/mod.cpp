#ifndef NULL
#define NULL nullptr
#endif

#include "mods/service.hpp"
#include "mods/svc/hook.h"
#include "mods/svc/log.h"

#include "d/actor/d_a_player.h"
#include "d/d_attention.h"
#include "d/d_com_inf_game.h"
#include "d/d_item_data.h"
#include "f_op/f_op_actor_mng.h"
#include "JSystem/J3DGraphBase/J3DDrawBuffer.h"
#include "m_Do/m_Do_ext.h"
#include "m_Do/m_Do_mtx.h"

DEFINE_MOD();

IMPORT_SERVICE(LogService, svc_log);
IMPORT_SERVICE(HookService, svc_hook);

static s16 s_triAngle = 0;

static void drawClawshotTriangles(const cXyz& targetPos, bool isEnemy, bool isAiming) {
    s_triAngle += 512;

    GXColor triColor;
    if (isEnemy) {
        triColor = { 255, 45, 35, 240 };
    } else if (isAiming) {
        triColor = { 255, 200, 20, 240 };
    } else {
        triColor = { 40, 210, 255, 240 };
    }

    const f32 radius = 28.0f + 4.0f * cM_ssin(s_triAngle * 2);
    const f32 triSize = 15.0f;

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
        const s16 angle = static_cast<s16>(s_triAngle + (i * 21845));
        const f32 cosA = cM_scos(angle);
        const f32 sinA = cM_ssin(angle);

        const f32 tipX = cosA * radius;
        const f32 tipY = sinA * radius;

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

using AttDrawFn = void (*)(dAttention_c*);
static AttDrawFn s_origAttDraw = nullptr;
static HookHandle s_attHookHandle = 0;

static void onAttentionDraw(dAttention_c* att) {
    if (att == nullptr) return;

    // 1. Reemplaza la flecha de Z/L por los 3 triángulos del Zarpa
    if (att->LockonTruth()) {
        fopAc_ac_c* target = att->LockonTarget(0);
        if (target != nullptr) {
            const bool isEnemy = (fopAcM_IsActor(target) && target->group == fopAc_ENEMY_e);
            drawClawshotTriangles(target->attention_info.position, isEnemy, false);
            return;
        }
    }

    // 2. Activa la mira de 3 triángulos al apuntar en primera persona (Arco / Resortera)
    daPy_py_c* player = daPy_getPlayerActorClass();
    if (player != nullptr && dComIfGp_checkPlayerStatus0(0, 0x00002000)) {
        const s16 yaw = player->shape_angle.y;
        const f32 dist = 350.0f;
        cXyz aimPos(
            player->current.pos.x + cM_ssin(yaw) * dist,
            player->current.pos.y + 135.0f,
            player->current.pos.z + cM_scos(yaw) * dist
        );
        drawClawshotTriangles(aimPos, false, true);
    }

    if (s_origAttDraw != nullptr) {
        s_origAttDraw(att);
    }
}

extern "C" {

MOD_EXPORT ModResult mod_initialize(ModError*) {
    auto fnPtr = &dAttention_c::Draw;
    void* targetAddr = *reinterpret_cast<void**>(&fnPtr);

    if (svc_hook->add_hook(mod_ctx, targetAddr, reinterpret_cast<void*>(onAttentionDraw),
                           reinterpret_cast<void**>(&s_origAttDraw), &s_attHookHandle) != MOD_OK) {
        svc_log->error(mod_ctx, "Error al enganchar dAttention_c::Draw");
        return MOD_ERROR;
    }

    svc_log->info(mod_ctx, "Clawshot Reticle & Aim hook active");
    return MOD_OK;
}

MOD_EXPORT ModResult mod_update(ModError*) {
    return MOD_OK;
}

MOD_EXPORT ModResult mod_shutdown(ModError*) {
    if (s_attHookHandle != 0) {
        svc_hook->remove_hook(mod_ctx, s_attHookHandle);
        s_attHookHandle = 0;
    }
    return MOD_OK;
}

}
