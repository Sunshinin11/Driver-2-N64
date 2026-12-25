import re
"""Remocao do GTE: cada trecho que usava registradores virtuais (SetRotMatrix/ldv0/rtv0tr/stlvnl...) passa a usar
funcoes de matematica nativa (port/compat/d2_xform.h), com a matriz passada por parametro.
Cada 'new' leva o marcador /*d2x*/ para o patch_engine reconhecer que ja foi aplicado."""

def register(P, R):
    # ---------------- handling.c ----------------
    P('Game/C/handling.c',
      "\tgte_SetRotMatrix(&c0->hd.where);\n\tgte_SetTransMatrix(&c0->hd.where);\n\n\tcar_cos = &car_cosmetics[c0->ap.model];\n",
      "\t/*d2x*/\n\tcar_cos = &car_cosmetics[c0->ap.model];\n")
    P('Game/C/handling.c',
      "\t\tgte_ldv0(&car_cos->cPoints[i]);\n\t\tgte_rtv0tr();\n\t\tgte_stlvnl(&outpoints[i]);\n",
      "\t\td2x_rtv_tr3(&c0->hd.where, &car_cos->cPoints[i], (int*)&outpoints[i]); /*d2x*/\n")
    P('Game/C/handling.c',
      "\tgte_SetRotMatrix(&cp->hd.where);\n\tgte_SetTransMatrix(&cp->hd.where);\n\n\tcar_cos = &car_cosmetics[cp->ap.model];\n\n\tboxDisp.vx = -car_cos->cog.vx;",
      "\t/*d2x*/\n\tcar_cos = &car_cosmetics[cp->ap.model];\n\n\tboxDisp.vx = -car_cos->cog.vx;")
    P('Game/C/handling.c',
      "\tgte_ldv0(&boxDisp);\n\tgte_rtv0tr();\n\n\tif (cp->controlType == CONTROL_TYPE_PURSUER_AI)",
      "\td2x_rtv_tr3(&cp->hd.where, &boxDisp, (int*)&cp->hd.oBox.location); /*d2x*/\n\n\tif (cp->controlType == CONTROL_TYPE_PURSUER_AI)")
    P('Game/C/handling.c',
      "\tgte_stlvnl(&cp->hd.oBox.location);\n\n\tSVECTOR svx",
      "\t/*d2x*/\n\n\tSVECTOR svx")
    P('Game/C/handling.c',
      "\tgte_ldsv(&svx);\n\n\tgte_rtir();\n\tcp->hd.oBox.length[1] = car_cos->colBox.vy;\n\tgte_stsv(&cp->hd.oBox.radii[0]);\n",
      "\td2x_rt_sv(&cp->hd.where, &svx, (SVECTOR*)&cp->hd.oBox.radii[0]); /*d2x*/\n\tcp->hd.oBox.length[1] = car_cos->colBox.vy;\n")
    P('Game/C/handling.c',
      "\tgte_ldsv(&svy);\n\tgte_rtir();\n\tcp->hd.oBox.length[2] = car_cos->colBox.vz;\n\tgte_stsv(&cp->hd.oBox.radii[1]);\n",
      "\td2x_rt_sv(&cp->hd.where, &svy, (SVECTOR*)&cp->hd.oBox.radii[1]); /*d2x*/\n\tcp->hd.oBox.length[2] = car_cos->colBox.vz;\n")
    P('Game/C/handling.c',
      "\tgte_ldsv(&svz);\n\tgte_rtir();\n\tgte_stsv(&cp->hd.oBox.radii[2]);\n",
      "\td2x_rt_sv(&cp->hd.where, &svz, (SVECTOR*)&cp->hd.oBox.radii[2]); /*d2x*/\n")

    # ---------------- wheelforces.c ----------------
    P('Game/C/wheelforces.c',
      "\t\tgte_ldv0(&car_cos->wheelDisp[i]);\n\n\t\tgte_rtv0tr();\n\t\tgte_stlvnl(wheelPos);\n",
      "\t\td2x_rtv_tr3(&cp->hd.where, &car_cos->wheelDisp[i], (int*)wheelPos); /*d2x*/\n")
    P('Game/C/wheelforces.c',
      "\tgte_SetRotMatrix(&cp->hd.where);\n\tgte_SetTransMatrix(&cp->hd.where);\n\n\tcount = 12;",
      "\t/*d2x*/\n\n\tcount = 12;")
    P('Game/C/wheelforces.c',
      "\t\tgte_ldv0(&car_cos->cPoints[count]);\n\n\t\tgte_rtv0tr();\n\n\t\tgte_stlvnl(pointPos);\n",
      "\t\td2x_rtv_tr3(&cp->hd.where, &car_cos->cPoints[count], (int*)pointPos); /*d2x*/\n")
    P('Game/C/wheelforces.c',
      "\t\t\tgte_SetTransMatrix(&cp->hd.where);\n\n\t\t\t_cl.extraangulardamping = 1;",
      "\t\t\t/*d2x*/\n\n\t\t\t_cl.extraangulardamping = 1;")

    # ---------------- bcollide.c ----------------
    P('Game/C/bcollide.c',
      "\t\tgte_SetRotMatrix(&cp->hd.where);\n\t\tgte_SetTransMatrix(&cp->hd.where);\n\n\t\tboxDisp.vx = -car_cos->cog.vx;",
      "\t\t/*d2x*/\n\n\t\tboxDisp.vx = -car_cos->cog.vx;")
    P('Game/C/bcollide.c',
      "\t\tgte_ldv0(&boxDisp);\n\t\tgte_rtv0tr();\n\t\tgte_stlvnl(&cd[0].x);\n",
      "\t\td2x_rtv_tr3(&cp->hd.where, &boxDisp, (int*)&cd[0].x); /*d2x*/\n")

    # ---------------- camera.c ----------------
    P('Game/C/camera.c',
      "\t\tgte_SetRotMatrix(&car_data[lp->cameraCarId].hd.where);\n\t\tgte_SetTransMatrix(&car_data[lp->cameraCarId].hd.where);\n",
      "\t\t/*d2x*/\n")
    P('Game/C/camera.c',
      "\t\tgte_ldv0(&boxDisp);\n\n\t\tgte_rtv0tr();\n\t\tgte_stlvnl(basePos);\n",
      "\t\td2x_rtv_tr3(&car_data[lp->cameraCarId].hd.where, &boxDisp, (int*)basePos); /*d2x*/\n")

    # ---------------- civ_ai.c ----------------
    P('Game/C/civ_ai.c',
      "\t\t\t\tgte_SetRotMatrix(&cp0->hd.where.m);\n\t\t\t\tgte_SetTransMatrix(&cp0->hd.where.m);\n\n\t\t\t\tboxDisp.vx = -car0_cos->cog.vx;",
      "\t\t\t\t/*d2x*/\n\n\t\t\t\tboxDisp.vx = -car0_cos->cog.vx;")
    P('Game/C/civ_ai.c',
      "\t\t\t\tgte_ldv0(&boxDisp);\n\t\t\t\tgte_rtv0tr();\n\t\t\t\tgte_stlvnl(&cd[0].x);\n",
      "\t\t\t\td2x_rtv_tr3(&cp0->hd.where, &boxDisp, (int*)&cd[0].x); /*d2x*/\n")

    # ---------------- pedest.c ----------------
    P('Game/C/pedest.c',
      "\t\tgte_SetRotMatrix(&cp1->hd.where);\n\t\tgte_SetTransMatrix(&cp1->hd.where);\n\n\t\tboxDisp.vx = -car_cos->cog.vx;",
      "\t\t/*d2x*/\n\n\t\tboxDisp.vx = -car_cos->cog.vx;")
    P('Game/C/pedest.c',
      "\t\tgte_ldv0(&boxDisp);\n\n\t\tgte_rtv0tr();\n\n\t\tgte_stlvnl(&cd[1].x);\n",
      "\t\td2x_rtv_tr3(&cp1->hd.where, &boxDisp, (int*)&cd[1].x); /*d2x*/\n")

    # ---------------- cor de entrada, TR e Z lidos direto do estado nativo ----------------
    R('Game/C/cars.c', r'MTC2\((\w+), 6\);', r'd2x_setrgbc(\1);')
    R('Game/C/draw.c', r'C2_TRX, C2_TRY, C2_TRZ', 'd2xf.tr[0], d2xf.tr[1], d2xf.tr[2]')
    R('Game/C/tile.c', r'C2_TRX, C2_TRY, C2_TRZ', 'd2xf.tr[0], d2xf.tr[1], d2xf.tr[2]')
    R('Game/C/targets.c', r'\(unsigned short\)C2_H\b', '(unsigned short)d2xf.h')
    R('Game/C/targets.c', r'\(unsigned int\)C2_SZ([123])\b', r'(unsigned int)d2xf.sz[\1]')
    R('Game/C/targets.c', r'\(short\)MFC2\(17\)', '(short)d2xf.sz[1]')
    R('Game/C/targets.c', r'\(short\)MFC2\(18\)', '(short)d2xf.sz[2]')
    R('Game/C/targets.c', r'\(short\)MFC2\(19\)', '(short)d2xf.sz[3]')


    # ---------------- LIBGTE.C: estado de geometria e funcoes sem uso saem ----------------
    P('PsyCross/src/psx/LIBGTE.C',
      "\tC2_ZSF3 = 341;\n\tC2_ZSF4 = 256;\n\tC2_H = 1000;\n\tC2_DQA = -98;\n\tC2_DQB = 340;\n\tC2_OFX = 0;\n\tC2_OFY = 0;\n",
      "\td2xf.zsf3 = 341;\n\td2xf.zsf4 = 256;\n\td2xf.h = 1000;\n\td2xf.dqa = -98;\n\td2xf.dqb = 340;\n\td2xf.ofx = 0;\n\td2xf.ofy = 0;\n")
    P('PsyCross/src/psx/LIBGTE.C',
      "\tC2_OFX = (ofx << 16);\n\tC2_OFY = (ofy << 16);\n",
      "\td2xf.ofx = (ofx << 16);\n\td2xf.ofy = (ofy << 16);\n")
    P('PsyCross/src/psx/LIBGTE.C',
      "void SetGeomScreen(int h)\n{\n\tC2_H = h;\n}",
      "void SetGeomScreen(int h)\n{\n\td2xf.h = (unsigned short)h;\n}")
    # D2-1a: MulMatrix0 como produto de matrizes direto (3 colunas, soma de 64 bits >> 12, saturacao em 16 bits), sem passar
    # por LDV0/RTV0/STSV do modelo de operacoes; deixa o mesmo estado do modelo (rot = m0, V0 e MAC/IR da ultima coluna)
    R('PsyCross/src/psx/LIBGTE.C',
      r'(?s)MATRIX\* MulMatrix0\(MATRIX\* m0, MATRIX\* m1, MATRIX\* m2\)\r?\n\{\r?\n#if 1\r?\n.*?\treturn m2;\r?\n\}\r?\n',
      'MATRIX* MulMatrix0(MATRIX* m0, MATRIX* m1, MATRIX* m2)\n{\n\t/*d2x-mm*/\n\td2x_mulmat0(m0, m1, m2);\n\treturn m2;\n}\n')

    # D2-1c: CalculateVolume, quadrado por componente direto (ir = (short)v; mac = ir*ir), sem LDLVL/SQR0/STLVNL do modelo
    R('Game/C/sound.c',
      r'(?:gte|d2x)_ldlvl\(&ofse\);\r?\n\t\t(?:gte|d2x)_sqr0\(\);\r?\n\t\t(?:gte|d2x)_stlvnl\(&ofse\);',
      '/*d2x-sq*/\n\t\t{ int sx = (short)ofse.vx, sy = (short)ofse.vy, sz = (short)ofse.vz; ofse.vx = sx * sx; ofse.vy = sy * sy; ofse.vz = sz * sz; }')

    # D2-1d: plotCarPolyB3 direto (NCLIP/OTZ/XY do cache de projecao, sem SXY/SZ/MAC do modelo)
    R('Game/C/cars.c',
      r'(?s)\t\td2_vc_car_rtpt3\(indices\);\r?\n\r?\n\t\t(?:gte|d2x)_nclip\(\);\r?\n\t\t(?:gte|d2x)_stopz\(&Z\);\r?\n\t\t(?:gte|d2x)_avsz3\(\);\r?\n\r?\n\t\tif \(Z > -1\) \r?\n\t\t\{\r?\n\t\t\td2_st_b4\(&prim->r0, FT3rgb \| 0x20000000\);\r?\n\r?\n\t\t\t(?:gte|d2x)_stsxy3\(&prim->x0, &prim->x1, &prim->x2\);\r?\n\r?\n\t\t\t(?:gte|d2x)_stotz\(&Z\);\r?\n',
      '\t\t/*d2x-b3*/\n\t\tint bnc, botz; d2_vc_car_b3(indices, d2_car_xy, &bnc, &botz); Z = bnc; if (Z > -1)\n\t\t{\n\t\t\td2_st_b4(&prim->r0, FT3rgb | 0x20000000);\n\t\t\tprim->x0 = (short)d2_car_xy[0]; prim->y0 = (short)(d2_car_xy[0] >> 16); prim->x1 = (short)d2_car_xy[1]; prim->y1 = (short)(d2_car_xy[1] >> 16); prim->x2 = (short)d2_car_xy[2]; prim->y2 = (short)(d2_car_xy[2] >> 16);\n\t\t\tZ = botz;\n')

    # D2-1e: plotCarPolyFT3 direto
    R('Game/C/cars.c',
      r'\t\td2_vc_car_rtpt3\(indices\);\r?\n\r?\n\t\t(?:gte|d2x)_nclip\(\);\r?\n\t\t(?:gte|d2x)_stopz\(&Z\);\r?\n\t\t(?:gte|d2x)_avsz3\(\);\r?\n\r?\n\t\tif \(Z > -1\) \r?\n\t\t\{\r?\n\t\t\tofse = pg->damageLevel\[src->originalindex\];\r?\n\t\t\td2_st_b4\(&prim->r0, FT3rgb\);',
      '\t\t/*d2x-ft3*/\n\t\tint bnc, botz; d2_vc_car_b3(indices, d2_car_xy, &bnc, &botz); Z = bnc;\n\n\t\tif (Z > -1) \n\t\t{\n\t\t\tofse = pg->damageLevel[src->originalindex];\n\t\t\td2_st_b4(&prim->r0, FT3rgb);')
    R('Game/C/cars.c',
      r'(?:gte|d2x)_stsxy3\(&prim->x0, &prim->x1, &prim->x2\);\r?\n\r?\n\t\t\t(?:gte|d2x)_stotz\(&Z\);\r?\n\r?\n\t\t\tsetPolyFT3\(prim\);',
      'prim->x0 = (short)d2_car_xy[0]; prim->y0 = (short)(d2_car_xy[0] >> 16); prim->x1 = (short)d2_car_xy[1]; prim->y1 = (short)(d2_car_xy[1] >> 16); prim->x2 = (short)d2_car_xy[2]; prim->y2 = (short)(d2_car_xy[2] >> 16);\n\n\t\t\tZ = botz;\n\n\t\t\tsetPolyFT3(prim);')

    # D2-B6 A1: plotCarPolyGT3Lit direto (cache de projecao + D2X_PVL para a luz dinamica) e sem setrgbc morto nos plotCarPoly*
    R('Game/C/cars.c',
      r'\t\td2_vc_car_rtpt3\(indices\);\r?\n\t\t(?:gte|d2x)_nclip\(\);\r?\n\r?\n\t\t(?:gte|d2x)_stopz\(&Z\);\r?\n\r?\n\t\t(?:gte|d2x)_avsz3\(\);\r?\n\r?\n\t\t(?:gte|d2x)_stotz\(&otz\);',
      '\t\t/*d2x-gt3l*/\n\t\td2_vc_car_b3(indices, d2_car_xy, &Z, &otz);')
    R('Game/C/cars.c',
      r'(?:gte|d2x)_stsxy3\(&prim->x0, &prim->x1, &prim->x2\);\r?\n\r?\n\t\t\tSVECTOR tmpPos;\r?\n\t\t\t(?:gte|d2x)_ldv0\(v0\);\r?\n\t\t\t(?:gte|d2x)_rtps\(\);\r?\n\t\t\t(?:gte|d2x)_stsv\(&tmpPos\);\r?\n(\t\t\tGetDLightLevel\(&tmpPos, \(u_int\*\)&prim->r0\);\r?\n)\r?\n\t\t\t(?:gte|d2x)_ldv0\(v1\);\r?\n\t\t\t(?:gte|d2x)_rtps\(\);\r?\n\t\t\t(?:gte|d2x)_stsv\(&tmpPos\);\r?\n(\t\t\tGetDLightLevel\(&tmpPos, \(u_int\*\)&prim->r1\);\r?\n)\r?\n\t\t\t(?:gte|d2x)_ldv0\(v2\);\r?\n\t\t\t(?:gte|d2x)_rtps\(\);\r?\n\t\t\t(?:gte|d2x)_stsv\(&tmpPos\);\r?\n(\t\t\tGetDLightLevel\(&tmpPos, \(u_int\*\)&prim->r2\);\r?\n)',
      'prim->x0 = (short)d2_car_xy[0]; prim->y0 = (short)(d2_car_xy[0] >> 16); prim->x1 = (short)d2_car_xy[1]; prim->y1 = (short)(d2_car_xy[1] >> 16); prim->x2 = (short)d2_car_xy[2]; prim->y2 = (short)(d2_car_xy[2] >> 16);\n\n\t\t\tSVECTOR tmpPos; D2XCam lcam; d2x_cam(&lcam);\n\t\t\tD2X_PVL(lcam, v0, tmpPos);\n\\1\t\t\tD2X_PVL(lcam, v1, tmpPos);\n\\2\t\t\tD2X_PVL(lcam, v2, tmpPos);\n\\3')
    R('Game/C/cars.c', r'\t(?:gte|d2x)_setrgbc\((?:GT3rgb|FT3rgb)\);\r?\n', '\t/*d2x-norgbc*/\n')
    # D2-B6 A2: DisplaySmoke e DisplaySpark (debris.c) com camera local e projecao direta, sem tocar em d2xf
    R('Game/C/debris.c',
      r'\t(?:gte|d2x)_SetTransVector\(&v\);\r?\n\t(?:gte|d2x)_SetRotMatrix\(&identity\);\r?\n',
      '\tD2XCam scam; d2x_cam_mv(&scam, &identity, &v); /*d2x-smoke*/\n')
    R('Game/C/debris.c',
      r'\t(?:gte|d2x)_ldv3\(&smokemesh\[0\], &smokemesh\[1\], &smokemesh\[2\]\);\r?\n\t(?:gte|d2x)_rtpt\(\);\r?\n',
      '\tint ssx[4], ssy[4]; unsigned int ssz[4];\n\tD2X_PV(scam, &smokemesh[0], ssx[0], ssy[0], ssz[0]); D2X_PV(scam, &smokemesh[1], ssx[1], ssy[1], ssz[1]);\n\tD2X_PV(scam, &smokemesh[2], ssx[2], ssy[2], ssz[2]); D2X_PV(scam, &smokemesh[3], ssx[3], ssy[3], ssz[3]);\n')
    R('Game/C/debris.c',
      r'\t(?:gte|d2x)_stsxy3\(&poly->x0, &poly->x1, &poly->x2\);\r?\n\r?\n\t(?:gte|d2x)_stsz\(&Z\);\r?\n\r?\n\t(?:gte|d2x)_ldv0\(&smokemesh\[3\]\);\r?\n\t(?:gte|d2x)_rtps\(\);\r?\n',
      '\tpoly->x0 = (short)ssx[0]; poly->y0 = (short)ssy[0]; poly->x1 = (short)ssx[1]; poly->y1 = (short)ssy[1]; poly->x2 = (short)ssx[2]; poly->y2 = (short)ssy[2];\n\tZ = (int)ssz[2];\n')
    R('Game/C/debris.c',
      r'(?:gte|d2x)_stsxy\(&poly->x3\);\r?\n(\t\taddPrim\(current->ot \+ smoke_z_offset, poly\);)',
      'poly->x3 = (short)ssx[3]; poly->y3 = (short)ssy[3];\n\\1')
    R('Game/C/debris.c',
      r'\t(?:gte|d2x)_SetRotMatrix\(&inv_camera_matrix\);\r?\n\t(?:gte|d2x)_SetTransVector\(&dummy\);\r?\n\r?\n\tv\[0\]\.vx = TrailPos\.vx;',
      '\tD2XCam kcam; d2x_cam_mv(&kcam, &inv_camera_matrix, &dummy); /*d2x-spark*/\n\n\tv[0].vx = TrailPos.vx;')
    R('Game/C/debris.c',
      r'\t(?:gte|d2x)_ldv3\(&v\[0\], &v\[1\], &v\[2\]\);\r?\n\t(?:gte|d2x)_rtpt\(\);\r?\n\r?\n\tsetPolyG3\(poly\);',
      '\tint ksx[3], ksy[3]; unsigned int ksz[3];\n\tD2X_PV(kcam, &v[0], ksx[0], ksy[0], ksz[0]); D2X_PV(kcam, &v[1], ksx[1], ksy[1], ksz[1]); D2X_PV(kcam, &v[2], ksx[2], ksy[2], ksz[2]);\n\n\tsetPolyG3(poly);')
    R('Game/C/debris.c',
      r'\t(?:gte|d2x)_stsz\(&z\);\r?\n\r?\n\tif \(z > 50\)',
      '\tz = (int)ksz[2];\n\n\tif (z > 50)')
    R('Game/C/debris.c',
      r'(?:gte|d2x)_stsxy3\(&poly->x0, &poly->x1, &poly->x2\);\r?\n(\t\taddPrim\(current->ot \+ \(z >> 3\), poly\);)',
      'poly->x0 = (short)ksx[0]; poly->y0 = (short)ksy[0]; poly->x1 = (short)ksx[1]; poly->y1 = (short)ksy[1]; poly->x2 = (short)ksx[2]; poly->y2 = (short)ksy[2];\n\\1')
    # D2-B6 A3: DrawRainDrops, DisplayLightReflections (debris.c) com camera local e projecao direta; rndrasm.c sem registrador FC
    R('Game/C/debris.c',
      r'\t(?:gte|d2x)_SetRotMatrix\(&inv_camera_matrix\);\r?\n\t(?:gte|d2x)_SetTransVector\(&dummy\);\r?\n\r?\n\tRainPtr = gRain;',
      '\tD2XCam rcam; d2x_cam_mv(&rcam, &inv_camera_matrix, &dummy); /*d2x-rain*/\n\n\tRainPtr = gRain;')
    R('Game/C/debris.c',
      r'(?:gte|d2x)_ldv0\(&v\);\r?\n\t\t\t(?:gte|d2x)_rtps\(\);\r?\n\r?\n\t\t\t(?:gte|d2x)_stsxy\(&poly->x0\);',
      '{ int px, py; unsigned int pz; D2X_PV(rcam, &v, px, py, pz); poly->x0 = (short)px; poly->y0 = (short)py; }')
    R('Game/C/debris.c',
      r'\t\t(?:gte|d2x)_ldv0\(&v\);\r?\n\t\t(?:gte|d2x)_rtps\(\);\r?\n\r?\n\t\td2_st_b4\(&poly->r2, col\);',
      '\t\tint rsx, rsy; unsigned int rsz; D2X_PV(rcam, &v, rsx, rsy, rsz);\n\n\t\td2_st_b4(&poly->r2, col);')
    R('Game/C/debris.c',
      r'(?:gte|d2x)_stsxy\(&poly->x2\);\r?\n\r?\n\t\t(?:gte|d2x)_stsz\(&z\);',
      'poly->x2 = (short)rsx; poly->y2 = (short)rsy;\n\n\t\tz = (int)rsz;')
    R('Game/C/debris.c',
      r'\t\t(?:gte|d2x)_SetTransVector\(v1\);\r?\n\r?\n\t\tApply_Inv_CameraMatrix\(v1\);\r?\n\r?\n\t\t(?:gte|d2x)_SetTransVector\(v1\);\r?\n\t\t(?:gte|d2x)_SetRotMatrix\(&face_camera\);',
      '\t\tApply_Inv_CameraMatrix(v1);\n\n\t\tD2XCam lcam; d2x_cam_mv(&lcam, &face_camera, v1); /*d2x-lrefl*/')
    R('Game/C/debris.c',
      r'\t\t(?:gte|d2x)_ldv0\(&vert\[0\]\);\r?\n\r?\n\t\t(?:gte|d2x)_rtps\(\);\r?\n\r?\n\t\t(?:gte|d2x)_stsz\(&z\);',
      '\t\tint lx[4], ly[4]; unsigned int lz[4];\n\t\tD2X_PV(lcam, &vert[0], lx[0], ly[0], lz[0]);\n\t\tz = (int)lz[0];')
    R('Game/C/debris.c',
      r'(?:gte|d2x)_stsxy\(&poly->x0\);\r?\n\r?\n\t\t\tvert\[2\]\.vy = \(z >> 3\) \+ 0xfa;',
      'poly->x0 = (short)lx[0]; poly->y0 = (short)ly[0];\n\n\t\t\tvert[2].vy = (z >> 3) + 0xfa;')
    R('Game/C/debris.c',
      r'(?:gte|d2x)_ldv3\(&vert\[1\], &vert\[2\], &vert\[3\]\);\r?\n\r?\n\t\t\t(?:gte|d2x)_rtpt\(\);\r?\n\r?\n\t\t\t(?:gte|d2x)_stsxy3\(&poly->x1, &poly->x2, &poly->x3\);',
      'D2X_PV(lcam, &vert[1], lx[1], ly[1], lz[1]); D2X_PV(lcam, &vert[2], lx[2], ly[2], lz[2]); D2X_PV(lcam, &vert[3], lx[3], ly[3], lz[3]);\n\t\t\tpoly->x1 = (short)lx[1]; poly->y1 = (short)ly[1]; poly->x2 = (short)lx[2]; poly->y2 = (short)ly[2]; poly->x3 = (short)lx[3]; poly->y3 = (short)ly[3];')
    R('Game/ASM/rndrasm.c', r'(?:gte|d2x)_ldfc\(&camera_position\);', 'd2_camvec = camera_position; /*d2x-fc*/')
    R('Game/ASM/rndrasm.c', r'\t(?:gte|d2x)_stfc\(&vfc\);', '\tvfc = d2_camvec; /*d2x-fc*/')
    R('Game/ASM/rndrasm.c', r'#define FRUSTUM_THRESHOLD \(-80\)\r?\n(?!VECTOR d2_camvec)', '#define FRUSTUM_THRESHOLD (-80)\nVECTOR d2_camvec; /*d2x-fc*/\n')
    # D2-B6 B1: tabela de pacotes de 0x38000 bytes por quadro no N64 (era 0x50000): o maior quadro medido usa 40 KB (hash [ORD], rota de 3471 quadros);
    # os limites do motor (draw.c/main.c, 'livre < 40000..60000') sao relativos a PRIMTAB_SIZE e ficam em 164..189 KB usados, 4x o pico medido
    P('Game/C/system.h', "#\tdefine PRIMTAB_SIZE 0x50000", "#\tifndef D2_PRIMTAB_BYTES\n#\t\tdefine D2_PRIMTAB_BYTES 0x38000\n#\tendif\n#\tdefine PRIMTAB_SIZE D2_PRIMTAB_BYTES")
    # D2-B6 A4: DrawTyreTracks com camera local (sem carregar rotacao/translacao no estado do modelo)
    R('Game/C/shadow.c',
      r'\t(?:gte|d2x)_SetRotMatrix\(&inv_camera_matrix\);\r?\n\t(?:gte|d2x)_SetTransVector\(&dummy\);\r?\n\r?\n\tD2XCam cam;\r?\n\t(?:gte|d2x)_cam\(&cam\);',
      '\tD2XCam cam; d2x_cam_mv(&cam, &inv_camera_matrix, &dummy); /*d2x-tyre*/')
    # D2-B6 A5: ShowFlare, ShowLight, ShowGroundLight, RoundShadow, DisplayWater (debris.c) e TannerShadow (motion_c.c): camera local
    def _fn_cam(name, rot, tr, camname):
        R('Game/C/debris.c',
          r'(void ' + name + r'\([^\n]*\)\r?\n\{(?:(?!\r?\n\}).)*?)\t(?:gte|d2x)_SetRotMatrix\(' + rot + r'\);\r?\n\t(?:gte|d2x)_SetTransVector\(' + tr + r'\);\r?\n((?:(?!\r?\n\}).)*?)D2XCam ' + camname + r'; d2x_cam\(&' + camname + r'\);',
          r'\1\2D2XCam ' + camname + '; d2x_cam_mv(&' + camname + ', ' + rot + ', ' + tr + '); /*d2x-cm*/', re.S)
    _fn_cam('ShowLight', '&identity', 'v1', 'fcam')
    _fn_cam('ShowGroundLight', '&inv_camera_matrix', '&dummy', 'fcam')
    _fn_cam('RoundShadow', '&inv_camera_matrix', '&dummy', 'fcam')
    _fn_cam('DisplayWater', '&inv_camera_matrix', '&dummy', 'wtc')
    R('Game/C/debris.c',
      r'(void ShowFlare\([^\n]*\)\r?\n\{(?:(?!\r?\n\}).)*?)\t(?:gte|d2x)_SetTransVector\(v1\);\r?\n((?:(?!\r?\n\}).)*?)\t(?:gte|d2x)_SetRotMatrix\(&temp_matrix\);\r?\n((?:(?!\r?\n\}).)*?)D2XCam fcam; d2x_cam\(&fcam\);',
      r'\1\2\3D2XCam fcam; d2x_cam_mv(&fcam, &temp_matrix, v1); /*d2x-cm*/', re.S)
    # D2-B9 lote 10: ShowLight1 e DrawCiv com camera explicita (rotacao/translacao dos proprios sites), sem ler o estado d2xf
    R('Game/C/debris.c',
      r'(void ShowLight1\([^\n]*\)\r?\n\{(?:(?!\r?\n\}).)*?)D2XCam fcam; d2x_cam\(&fcam\);',
      r'\1D2XCam fcam; d2x_cam_mv(&fcam, &identity, v1); /*d2x-cm*/', re.S)
    R('Game/C/motion_c.c',
      r'D2XCam pcam; d2x_cam\(&pcam\);',
      'D2XCam pcam; d2x_cam_rt(&pcam, &workmatrix, (const int *)&pos1); /*d2x-cm*/')
    # D2-B9 lote 13b: sprite shadow e HandleBirds sem estado
    P('Game/C/draw.c', "\t\t\td2x_SetRotMatrix(&shadowMatrix);\n\t\t\td2x_cam_set_rot(&scam, &shadowMatrix); /*d2x-c7*/", "\t\t\td2x_cam_set_rot(&scam, &shadowMatrix); /*d2x-c7*/ /*d2x-ns*/")
    P('Game/C/draw.c', "\t\t\td2x_SetRotMatrix(&face_camera);\n\t\t\td2x_cam_set_rot(&scam, &face_camera); /*d2x-c7*/", "\t\t\td2x_cam_set_rot(&scam, &face_camera); /*d2x-c7*/ /*d2x-ns*/")
    P('Game/C/debris.c', "\td2x_SetRotMatrix(&identity);\n\n\tbright = 128;", "\t/*d2x-bd*/\n\n\tbright = 128;")
    P('Game/C/debris.c', "\t\td2x_SetTransVector(&pos);\n\n\t\tif (pauseflag == 0 && pos.vz > 13500)", "\t\tD2XCam bdc; d2x_cam_mv(&bdc, &identity, &pos); /*d2x-bd*/\n\n\t\tif (pauseflag == 0 && pos.vz > 13500)")
    P('Game/C/debris.c', "\t\td2x_ldv3(&vertPos[0], &vertPos[1], &vertPos[2]);\n\t\td2x_rtpt();\n\n\t\tprimptr = (POLY_FT4*)current->primptr;",
      "\t\tint bx0, by0, bx1, by1, bx2, by2, bx3, by3; unsigned int bz0, bz1, bz2, bz3; /*d2x-bd*/\n\t\tD2X_PV(bdc, &vertPos[0], bx0, by0, bz0); D2X_PV(bdc, &vertPos[1], bx1, by1, bz1); D2X_PV(bdc, &vertPos[2], bx2, by2, bz2);\n\n\t\tprimptr = (POLY_FT4*)current->primptr;")
    P('Game/C/debris.c', "\t\td2x_stsz(&z);\n\t\tif (z < 150)\n\t\t\tcontinue;\n\n\t\td2x_stsxy3(&primptr->x0, &primptr->x1, &primptr->x2);\n\n\t\td2x_ldv0(&vertPos[3]);\n\t\td2x_rtps();\n\n\t\td2x_stsxy(&primptr->x3);\n",
      "\t\tz = (int)bz2; /*d2x-bd*/\n\t\tif (z < 150)\n\t\t\tcontinue;\n\n\t\tprimptr->x0 = (short)bx0; primptr->y0 = (short)by0; primptr->x1 = (short)bx1; primptr->y1 = (short)by1; primptr->x2 = (short)bx2; primptr->y2 = (short)by2;\n\n\t\tD2X_PV(bdc, &vertPos[3], bx3, by3, bz3);\n\t\tprimptr->x3 = (short)bx3; primptr->y3 = (short)by3;\n")
    # D2-B9 lote 13c: ShowLight1 do chamador e AddRainDrops sem estado
    P('Game/C/debris.c', "\tApply_Inv_CameraMatrix(&v1);\n\n\td2x_SetRotMatrix(&identity);\n\td2x_SetTransVector(&v1);\n\n\tShowLight1(", "\tApply_Inv_CameraMatrix(&v1);\n\n\t/*d2x-ns*/ ShowLight1(")
    P('Game/C/debris.c', "\td2x_SetRotMatrix(&camera_matrix);\n\td2x_SetTransVector(&camera_position);\n\n\ti = 0;\n\twhile (i < count) ", "\tMATRIX rcm = camera_matrix; rcm.t[0] = camera_position.vx; rcm.t[1] = camera_position.vy; rcm.t[2] = camera_position.vz; /*d2x-rd*/\n\n\ti = 0;\n\twhile (i < count) ")
    P('Game/C/debris.c', "\t\td2x_ldv0(&v);\n\t\td2x_rtv0tr();\n\n\t\trt = &gRain[RainIndex];", "\t\trt = &gRain[RainIndex]; /*d2x-rd*/")
    P('Game/C/debris.c', "\t\td2x_stlvnl(&rt->position);\n\n\t\t// OBSOLETE DRIVER 1 CODE", "\t\td2x_rtv_tr3(&rcm, &v, (int*)&rt->position); /*d2x-rd*/\n\n\t\t// OBSOLETE DRIVER 1 CODE")
    # D2-B9 lote 13: viewport (ofx/ofy/h) em d2xvp, fora do modelo de registradores
    P('PsyCross/src/psx/LIBGTE.C', "\td2xf.h = 1000;\n\td2xf.dqa = -98;\n\td2xf.dqb = 340;\n\td2xf.ofx = 0;\n\td2xf.ofy = 0;\n",
      "\td2xf.h = 1000;\n\td2xf.dqa = -98;\n\td2xf.dqb = 340;\n\td2xf.ofx = 0;\n\td2xf.ofy = 0;\n\td2xvp.h = 1000; d2xvp.ofx = 0; d2xvp.ofy = 0; /*d2x-vp*/\n")
    P('PsyCross/src/psx/LIBGTE.C', "\td2xf.ofx = (ofx << 16);\n\td2xf.ofy = (ofy << 16);\n", "\td2xf.ofx = (ofx << 16);\n\td2xf.ofy = (ofy << 16);\n\td2xvp.ofx = (ofx << 16); d2xvp.ofy = (ofy << 16); /*d2x-vp*/\n")
    P('PsyCross/src/psx/LIBGTE.C', "\td2xf.h = (unsigned short)h;\n", "\td2xf.h = (unsigned short)h;\n\td2xvp.h = (unsigned short)h; /*d2x-vp*/\n")
    # D2-B9 lote 12: ApplyMatrix/ApplyMatrixSV como conta pura; RenderModel(NULL) herda a camera explicita; sem SetRotMatrix/SetTransVector nos sites com camera local
    P('PsyCross/src/psx/LIBGTE.C',
      "#if 1\n\t// correct Psy-Q implementation\n\td2x_SetRotMatrix(m);\n\td2x_ldv0(v0);\n\td2x_rtv0();\n\td2x_stlvnl(v1);\n#else",
      "#if 1\n\t{ /*d2x-am*/ const long long ax = v0->vx, ay = v0->vy, az = v0->vz;\n\tv1->vx = (int)((m->m[0][0] * ax + m->m[0][1] * ay + m->m[0][2] * az) >> 12);\n\tv1->vy = (int)((m->m[1][0] * ax + m->m[1][1] * ay + m->m[1][2] * az) >> 12);\n\tv1->vz = (int)((m->m[2][0] * ax + m->m[2][1] * ay + m->m[2][2] * az) >> 12); }\n#else")
    P('PsyCross/src/psx/LIBGTE.C',
      "#if 1\n\t// correct Psy-Q implementation\n\td2x_SetRotMatrix(m);\n\td2x_ldv0(v0);\n\td2x_rtv0();\n\td2x_stsv(v1);\n#else",
      "#if 1\n\td2x_rt_sv(m, v0, v1); /*d2x-am*/\n#else")
    P('Game/C/debris.c', "\tSetRotMatrix(&cp->hd.drawCarMat);\n\tSetVec(&smid, 0, 0, -500);\n\tApplyRotMatrix(&smid, &toss);",
      "\tSetVec(&smid, 0, 0, -500);\n\tApplyMatrix(&cp->hd.drawCarMat, &smid, &toss); /*d2x-am*/")
    P('Game/C/debris.c', "\t\tApplyRotMatrix(&s1[i], &toss);", "\t\tApplyMatrix(&cp->hd.drawCarMat, &s1[i], &toss); /*d2x-am*/")
    P('Game/C/event.c', "\tSetRotMatrix(&inv_camera_matrix);\n\t_MatrixRotate(&spoke[0]);\n\t_MatrixRotate(&spoke[1]);",
      "\t_MatrixRotateM(&inv_camera_matrix, &spoke[0]); /*d2x-am*/\n\t_MatrixRotateM(&inv_camera_matrix, &spoke[1]);")
    P('Game/C/debris.c', "\tSetRotMatrix(&inv_camera_matrix);\n\n\td2x_SetTransVector(&dummy);\n\tD2XCam hcam;",
      "\t/*d2x-ns*/ D2XCam hcam;")
    P('Game/C/shadow.c', "\td2x_SetTransVector(&dummy);\n\td2x_SetRotMatrix(&inv_camera_matrix);\n\tD2XCam shcam;", "\t/*d2x-ns*/ D2XCam shcam;")
    P('Game/C/shadow.c', "D2XCam sqc; d2x_cam(&sqc);", "D2XCam sqc; d2x_cam_get(&sqc);")
    R('Game/C/tile.c', r'd2x_cam\(&tcam\); /\*d2x-t0\*/', 'd2x_cam_get(&tcam); /*d2x-t0*/')
    R('Game/C/tile.c', r'd2x_cam\(&mcam\);', 'd2x_cam_get(&mcam);')
    P('Game/C/draw.c', "\t\td2x_SetTransVector(pos);\n\n\t\tMulMatrix0(&inv_camera_matrix, matrix, &comb);\n\t\tSetRotMatrix(&comb);\n",
      "\t\t/*d2x-ns*/ MulMatrix0(&inv_camera_matrix, matrix, &comb);\n")
    P('Game/C/draw.c', "\telse d2x_cam(&rcam);\n\td2_drawcam = &rcam;", "\telse d2x_cam_get(&rcam); /*d2x-c6*/\n\td2_drawcam = &rcam;")
    P('Game/C/cars.c', "\td2x_SetRotMatrix(matrix);\n\td2x_rtv_pos(matrix, pos, &cog, &modelLocation);\n\td2x_SetTransVector(&modelLocation);\n",
      "\t/*d2x-ns*/ d2x_rtv_pos(matrix, pos, &cog, &modelLocation);\n")
    # D2-B9 lote 11: bomberman, cones do trailblazer, objetos quebrados e roda-gigante com camera explicita (d2_drawcam), sem SetRotMatrix/SetTransVector
    R('Game/C/bomberman.c',
      r'\t\t\t(?:gte|d2x)_SetRotMatrix\(&object_matrix\);\r?\n\t\t\t(?:gte|d2x)_SetTransVector\(&pos\);\r?\n',
      '\t\t\tD2XCam bcm; d2x_cam_mv(&bcm, &object_matrix, &pos); /*d2x-cm*/\n')
    R('Game/C/bomberman.c',
      r'\t\t\t\tPlotMDL_less_than_128\(gBombModel\);',
      '\t\t\t\td2_drawcam = &bcm; PlotMDL_less_than_128(gBombModel); d2_drawcam = 0; /*d2x-cm*/')
    R('Game/C/debris.c',
      r'\t\t\t(?:gte|d2x)_SetRotMatrix\(&object_matrix\);\r?\n\t\t\t(?:gte|d2x)_SetTransVector\(&pos\);\r?\n(\r?\n\t\t\tpos\.vx = dam->vx;)',
      '\t\t\tD2XCam dcm; d2x_cam_mv(&dcm, &object_matrix, &pos); /*d2x-cm*/\n\\1')
    R('Game/C/debris.c',
      r'\t\t\t\t\tPlotMDL_less_than_128\(model\);',
      '\t\t\t\t\td2_drawcam = &dcm; PlotMDL_less_than_128(model); d2_drawcam = 0; /*d2x-cm*/')
    R('Game/C/drivinggames.c',
      r'\t(?:gte_|d2x_)?SetRotMatrix\(&object_matrix\);\r?\n\r?\n\t(?:gte|d2x)_SetTransVector\(&pos\);\r?\n',
      '\tD2XCam ccm; d2x_cam_mv(&ccm, &object_matrix, &pos); /*d2x-cm*/\n')
    R('Game/C/drivinggames.c',
      r'\tPlotMDL_less_than_128\(gTrailblazerConeModel\);',
      '\td2_drawcam = &ccm; PlotMDL_less_than_128(gTrailblazerConeModel); d2_drawcam = 0; /*d2x-cm*/')
    R('Game/C/event.c',
      r'(\t\tcarPos\.v[xyz] = pos->v[xyz] [+-] offset\.v[xyz];\r?\n\t\tcarPos\.vz = pos->vz [+-] offset\.vz;\r?\n)\t\t(?:gte|d2x)_SetTransVector\(&carPos\);\r?\n\r?\n\t\tRenderModel\(model, NULL, NULL, 0, 0, 1, 0\);',
      '\\1\t\t{ D2XCam wcm; d2x_cam_mv(&wcm, &inv_camera_matrix, &carPos); d2_drawcam = &wcm; RenderModel(model, NULL, NULL, 0, 0, 1, 0); d2_drawcam = 0; } /*d2x-cm*/')
    R('Game/C/motion_c.c',
      r'\t(?:gte|d2x)_SetRotMatrix\(&inv_camera_matrix\);\r?\n\t(?:gte|d2x)_SetTransVector\(&dummy\);\r?\n\r?\n\t(?:gte|d2x)_ldv3\(&vert\[0\], &vert\[1\], &vert\[2\]\);\r?\n\t(?:gte|d2x)_rtpt\(\);\r?\n\r?\n\t(?:gte|d2x)_stsxy3\(&curPoly->x0, &curPoly->x1, &curPoly->x2\);\r?\n\t(?:gte|d2x)_stsz3\(&z0, &z1, &z2\);\r?\n\r?\n\t(?:gte|d2x)_ldv0\(&vert\[3\]\);\r?\n\r?\n\t(?:gte|d2x)_rtps\(\);\r?\n\r?\n\t(?:gte|d2x)_stsxy\(&curPoly->x3\);\r?\n\t(?:gte|d2x)_stsz\(&z3\);\r?\n',
      '\tD2XCam tcam; d2x_cam_mv(&tcam, &inv_camera_matrix, &dummy); /*d2x-tanner*/\n\tint tsx[4], tsy[4]; unsigned int tsz[4];\n\tD2X_PV(tcam, &vert[0], tsx[0], tsy[0], tsz[0]); D2X_PV(tcam, &vert[1], tsx[1], tsy[1], tsz[1]); D2X_PV(tcam, &vert[2], tsx[2], tsy[2], tsz[2]); D2X_PV(tcam, &vert[3], tsx[3], tsy[3], tsz[3]);\n\tcurPoly->x0 = (short)tsx[0]; curPoly->y0 = (short)tsy[0]; curPoly->x1 = (short)tsx[1]; curPoly->y1 = (short)tsy[1]; curPoly->x2 = (short)tsx[2]; curPoly->y2 = (short)tsy[2]; curPoly->x3 = (short)tsx[3]; curPoly->y3 = (short)tsy[3];\n\tz0 = (int)tsz[0]; z1 = (int)tsz[1]; z2 = (int)tsz[2]; z3 = (int)tsz[3];\n')
    # D2-1f: plotCarPolyGT3 direto (a cor vem de nlist[].pad, nao do GTE; setrgbc fica por causa das outras funcoes)
    R('Game/C/cars.c',
      r'\t\td2_vc_car_rtpt3\(indices\);\r?\n\t\t(?:gte|d2x)_nclip\(\);\r?\n\r?\n\t\t(?:gte|d2x)_stopz\(&Z\);\r?\n\r?\n\t\t(?:gte|d2x)_avsz3\(\);\r?\n\t\t\r?\n\t\t(?:gte|d2x)_stotz\(&otz\);',
      '\t\t/*d2x-gt3*/\n\t\td2_vc_car_b3(indices, d2_car_xy, &Z, &otz);')
    R('Game/C/cars.c',
      r'(?:gte|d2x)_stsxy3\(&prim->x0, &prim->x1, &prim->x2\);\r?\n\r?\n\t\t\tsetPolyGT3\(prim\);',
      'prim->x0 = (short)d2_car_xy[0]; prim->y0 = (short)(d2_car_xy[0] >> 16); prim->x1 = (short)d2_car_xy[1]; prim->y1 = (short)(d2_car_xy[1] >> 16); prim->x2 = (short)d2_car_xy[2]; prim->y2 = (short)(d2_car_xy[2] >> 16);\n\n\t\t\tsetPolyGT3(prim);')

    # D2-8b: triangulos de carro (GT3 e FT3) passam pelo gancho d2_car_gt3q/d2_car_ft3q; sem -DD2_CAR_PERSP os ganchos sao inline e nao mudam nada
    R('Game/C/cars.c',
      r'(setPolyGT3\(prim\);\r?\n\t\t\taddPrim\([^\n]*\);\r?\n\r?\n\t\t\t)prim\+\+;',
      r'\1prim = (POLY_GT3 *)((char *)prim + d2_car_gt3q(prim, (int)sizeof(POLY_GT3)));')
    R('Game/C/cars.c',
      r'(setPolyFT3\(prim\);\r?\n\t\t\taddPrim\([^\n]*\);\r?\n\r?\n\t\t\t)prim\+\+;',
      r'\1prim = (POLY_FT3 *)((char *)prim + d2_car_ft3q(prim, (int)sizeof(POLY_FT3)));')

    # D2-B1: triangulo gouraud de carro vira pacote proprio do port (0xB7, mesmo layout de 9 palavras, sem comando de GPU do PS1)
    R('Game/C/cars.c',
      r'(setPolyGT3\(prim\));(\r?\n\t\t\taddPrim\([^\n]*\);\r?\n\r?\n\t\t\tprim = \(POLY_GT3 \*\)\(\(char \*\)prim \+ d2_car_gt3q)',
      r'\1, setcode(prim, 0xB7);\2')

    # D2-B2: FT3 (0xB8) e F3 (0xB9) de carro, opacos, tambem viram pacotes proprios
    R('Game/C/cars.c',
      r'(setPolyFT3\(prim\));(\r?\n\t\t\taddPrim\([^\n]*\);\r?\n\r?\n\t\t\tprim = \(POLY_FT3 \*\)\(\(char \*\)prim \+ d2_car_ft3q)',
      r'\1, setcode(prim, 0xB8);\2')
    R('Game/C/cars.c',
      r'(setPolyF3\(prim\));(\r?\n\t\t\taddPrim\(ot \+ \(Z >> 1\), prim\);)',
      r'\1, setcode(prim, 0xB9);\2')

    # D2-B3: grade do ceu (FT4 opaco, sem setSemiTrans) vira o pacote proprio de quad 0xB3
    R('Game/C/sky.c',
      r'(POLY_FT4\* poly = \(POLY_FT4\*\)current->primptr;\r?\n\t\t\tsetPolyFT4\(poly\));(\r?\n\t\t\tpoly->r0 = r;)',
      r'\1, setcode(poly, 0xB3);\2')


    # D2-B4: todo FT4 do motor (setPolyFT4 e a palavra de cor plotContext.colour) nasce como pacote proprio 0xBC (opaco); setSemiTrans liga o bit 1 -> 0xBE
    R('PsyCross/include/psx/libgpu.h', r'(#define setPolyFT4\(p\)\s+setlen\(p, 9\),\s+setcode\(p, )0x2c', r'\g<1>0xbc')
    R('PsyCross/include/psx/libgpu.h', r'(#define setPolyFT4\(p\)[^\n]*\n)(?!#define setPolyFT4ps1)', r'\1#define setPolyFT4ps1(p)\tsetlen(p, 9),  setcode(p, 0x2c)   /* FT4 estatico (tela de carga, icone de CD): continua com o comando do PS1 */\n')
    R('Game/C/loadview.c', r'setPolyFT4\(&p\)', r'setPolyFT4ps1(&p)')
    R('Game/C/spool.c', r'setPolyFT4\(&cd_sprite\)', r'setPolyFT4ps1(&cd_sprite)')
    for _f in ('draw.c', 'tile.c', 'debris.c', 'cars.c', 'job_fx.c', 'shadow.c'):
        R('Game/C/' + _f, r'0x2[cC]((?:0{6})|(?:808080))(?![0-9a-fA-F])', r'0xBC\1')
        R('Game/C/' + _f, r'0x2[eE]000000(?![0-9a-fA-F])', r'0xBE000000')

    # D2-B5: tile/sprite (0x60..0x7C -> 0xC0..0xDC) e linhas (0x40..0x5C -> 0x80..0x9C) nascem como pacotes proprios; setSemiTrans/setShadeTex seguem ligando os bits 1/0
    for _m, _old, _new in (('setSprt8', '74', 'd4'), ('setSprt16', '7c', 'dc'), ('setSprt', '64', 'c4'), ('setTile1', '68', 'c8'), ('setTile8', '70', 'd0'), ('setTile16', '78', 'd8'), ('setTile', '60', 'c0'),
                           ('setLineF2', '40', '80'), ('setLineG2', '50', '90'), ('setLineF3', '48', '88'), ('setLineG3', '58', '98'), ('setLineF4', '4c', '8c'), ('setLineG4', '5c', '9c')):
        R('PsyCross/include/psx/libgpu.h', r'(#define ' + _m + r'\(p\)\s+setlen\(p, \d+\),\s+setcode\(p, )0x' + _old + r'\)', r'\g<1>0x' + _new + ')')

    # D2-B5 fatia 2: F4/G3/GT3/G4/GT4 nascem como pacotes proprios (F4 0x28->0xe8, G3 0x30->0xf0, GT3 0x34->0xf4, G4 0x38->0xf8, GT4 0x3c->0xfc; bit 1 = semitransparente, bit 0 = sem sombreamento, como no PS1)
    for _m, _old, _new in (('setPolyF4', '28', 'e8'), ('setPolyG3', '30', 'f0'), ('setPolyGT3', '34', 'f4'), ('setPolyG4', '38', 'f8'), ('setPolyGT4', '3c', 'fc')):
        R('PsyCross/include/psx/libgpu.h', r'(#define ' + _m + r'\(p\)\s+setlen\(p, \d+\),\s+setcode\(p, )0x' + _old + r'\)', r'\g<1>0x' + _new + ')')
    # D2-B7 item 1: F3/FT3 (nao de carro) nascem proprios (F3 0x20->0xa8, FT3 0x24->0xac; bit 1 semitransparente, bit 0 sem sombreamento); os de carro seguem 0xb9/0xb8 por setcode depois
    for _m, _old, _new in (('setPolyF3', '20', 'a8'), ('setPolyFT3', '24', 'ac')):
        R('PsyCross/include/psx/libgpu.h', r'(#define ' + _m + r'\(p\)\s+setlen\(p, \d+\),\s+setcode\(p, )0x' + _old + r'\)', r'\g<1>0x' + _new + ')')
    R('Game/C/debris.c', r'\| 0x3c000000 \|', r'| 0xfc000000 |')
    R('Game/C/shadow.c', r"spolys->code = '2';", r"spolys->code = 0xf2;")

    # D2-B5 fatia 2b: DR_TPAGE (0xA6) e DR_ENV (0xA4) com campos proprios (sem palavras de comando GP0 0xE1..0xE5); DR_MODE/DR_AREA seguem GP0
    R('PsyCross/include/psx/libgpu.h', r'(#define setDrawTPage\(p, dfe, dtd, tpage\)\t\\\n)\t\tsetlen\(p, 1\),\t\\\n\t\t\(\(p\)->code\[0\] = PSX_LEW\(_get_mode\(dfe, dtd, tpage\)\)\)',
      'static inline void d2_set_tpage_pkt(void *p, int dfe, int dtd, int tpage) { unsigned char *b = (unsigned char *)p; *(unsigned short *)(b + 8) = (unsigned short)(tpage & 0x1ff); b[10] = (unsigned char)((dtd ? 1 : 0) | (dfe ? 2 : 0)); b[11] = 0xA6; }\n'
      + r'\1' + '\t\tsetlen(p, 1),\t\\\n\t\td2_set_tpage_pkt(p, dfe, dtd, tpage)')
    R('PsyCross/src/psx/LIBGPU.C', r'void SetDrawEnv\(DR_ENV\* dr_env, DRAWENV\* env\)\n\{.*?\n\tsetlen\(dr_env, 5\);\n\}',
      lambda m: """void SetDrawEnv(DR_ENV* dr_env, DRAWENV* env)
{
	/* D2-B5: campos proprios, sem palavras de comando GP0 (decodificados em d2_native_drawenv_own) */
	unsigned char *b = (unsigned char *)dr_env;
	*(unsigned short *)(b + 8) = (unsigned short)(env->tpage & 0x1FF); b[10] = (unsigned char)((env->dtd != 0 ? 1 : 0) | (env->dfe != 0 ? 2 : 0)); b[11] = 0xA4;
	short *s = (short *)(b + 12);
	s[0] = (short)(env->clip.x & 0x3FF); s[1] = (short)(env->clip.y & 0x3FF);
	s[2] = (short)((env->clip.x + env->clip.w - 1) & 0x3FF); s[3] = (short)((env->clip.y + env->clip.h - 1) & 0x3FF);
	s[4] = (short)(env->ofs[0] & 0x7FF); s[5] = (short)(env->ofs[1] & 0x3FF);
	b[24] = (unsigned char)(((256 - env->tw.w) >> 3) & 0x1F); b[25] = (unsigned char)(((256 - env->tw.h) >> 3) & 0x1F);
	b[26] = (unsigned char)((env->tw.x >> 3) & 0x1F); b[27] = (unsigned char)((env->tw.y >> 3) & 0x1F);

	setlen(dr_env, 5);
}""", re.S)

    # D2-B8 item 1: DR_MODE (0xA2), DR_AREA (0xA1), DR_MOVE (0xA3), DR_LOAD (0xA5) com campos proprios (sem palavras de comando GP0 0xE1..0xE4/0x01/0x80/0xA0)
    R('PsyCross/include/psx/libgpu.h', r'(#define setDrawMode\(p, dfe, dtd, tpage, tw\) \t\t\\\n)\t\tsetlen\(p, 3\),\t\t\t\t\t\\\n\t\t\(\(p\)->code\[0\] = PSX_LEW\(_get_mode\(dfe, dtd, tpage\)\)\),\t\\\n\t\t\(\(p\)->code\[1\] = PSX_LEW\(_get_tw\(\(RECT16 \*\)tw\)\)\)',
      'static inline void d2_set_mode_pkt(void *p, int dfe, int dtd, int tpage, const short *tw) { unsigned char *b = (unsigned char *)p; *(unsigned short *)(b + 8) = (unsigned short)(tpage & 0x1ff); b[10] = (unsigned char)((dtd ? 1 : 0) | (dfe ? 2 : 0) | (tw ? 0 : 4)); b[11] = 0xA2; if (tw) { b[12] = (unsigned char)(((256 - tw[2]) >> 3) & 0x1F); b[13] = (unsigned char)(((256 - tw[3]) >> 3) & 0x1F); b[14] = (unsigned char)((tw[0] >> 3) & 0x1F); b[15] = (unsigned char)((tw[1] >> 3) & 0x1F); } }\n'
      + r'\1' + '\t\tsetlen(p, 2),\t\t\t\t\t\\\n\t\td2_set_mode_pkt(p, dfe, dtd, tpage, (const short *)(tw))')
    R('PsyCross/include/psx/libgpu.h', r'\(\(pt\)->code\[0\] = PSX_LEW\(0xa0000000\)\),', '(((unsigned char *)(pt))[11] = 0xA5, ((unsigned char *)(pt))[8] = ((unsigned char *)(pt))[9] = ((unsigned char *)(pt))[10] = 0),')
    R('PsyCross/include/psx/libgpu.h', r'\(\(pt\)->p\[_get_len\(rect\)-4\] = 0x01000000\)', '(0)')
    R('PsyCross/include/psx/libgpu.h', r'\(\(void\)0\)(\t\\\n\t\) : \( \\)', r'(0)\1')
    R('PsyCross/src/psx/LIBGPU.C', r'void SetDrawArea\(DR_AREA\* p, RECT16\* r\)\n\{.*?\n\tsetlen\(p, 2\);\n\}',
      lambda m: """void SetDrawArea(DR_AREA* p, RECT16* r)
{
	/* D2-B8: campos proprios (0xA1): x0 @8, x1 baixo @10, y0|x1 alto<<10 @12, y1 @14 */
	unsigned char *b = (unsigned char *)p;
	const int x0 = r->x & 0x3FF, y0 = r->y & 0x3FF, x1 = (r->x + r->w) & 0x3FF, y1 = (r->y + r->h) & 0x3FF;
	*(unsigned short *)(b + 8) = (unsigned short)x0; b[10] = (unsigned char)(x1 & 0xFF); b[11] = 0xA1;
	*(unsigned short *)(b + 12) = (unsigned short)(y0 | ((x1 >> 8) << 10)); *(unsigned short *)(b + 14) = (unsigned short)y1;

	setlen(p, 2);
}""", re.S)
    R('PsyCross/src/psx/LIBGPU.C', r'void SetDrawMove\(DR_MOVE\* p, RECT16\* rect, int x, int y\)\n\{.*?\n\tsetlen\(p, len\);\n\}',
      lambda m: """void SetDrawMove(DR_MOVE* p, RECT16* rect, int x, int y)
{
	char len;

	len = 5;

	if (rect->w == 0 || rect->h == 0)
		len = 0;

	/* D2-B8: campos proprios (0xA3): origem x,y,w,h @12..18, destino x,y @20,22 */
	unsigned char *b = (unsigned char *)p;
	b[8] = b[9] = b[10] = 0; b[11] = 0xA3;
	short *s = (short *)(b + 12);
	s[0] = rect->x; s[1] = rect->y; s[2] = rect->w; s[3] = rect->h; s[4] = (short)x; s[5] = (short)y;

	setlen(p, len);
}""", re.S)

    # D2-B8 item 3 (lote 1): rotacao de vetor com a matriz explicita (_MatrixRotateM) e camera local (d2x_cam_mv) em vez de SetRotMatrix/SetTransVector globais
    P('Game/C/convert.c',
      "void _MatrixRotate(VECTOR *pos)\n{\n\tVECTOR temp;\n\n\tApplyRotMatrixLV(pos, &temp);\n\n\tpos->vx = temp.vx;\n\tpos->vy = temp.vy;\n\tpos->vz = temp.vz;\n}\n",
      "void _MatrixRotate(VECTOR *pos)\n{\n\tVECTOR temp;\n\n\tApplyRotMatrixLV(pos, &temp);\n\n\tpos->vx = temp.vx;\n\tpos->vy = temp.vy;\n\tpos->vz = temp.vz;\n}\n\n/*d2x-rm*/ void _MatrixRotateM(const MATRIX *m, VECTOR *pos)\n{\n\tVECTOR temp;\n\n\td2x_rot_lv(m, pos, &temp);\n\n\tpos->vx = temp.vx;\n\tpos->vy = temp.vy;\n\tpos->vz = temp.vz;\n}\n")
    P('Game/C/convert.h', "extern void _MatrixRotate(VECTOR *pos); // 0x0002D51C", "extern void _MatrixRotate(VECTOR *pos); // 0x0002D51C\nextern void _MatrixRotateM(const MATRIX *m, VECTOR *pos); /*d2x-rm*/")
    P('Game/C/denting.c', "\tSetRotMatrix(&cp->hd.where);\n\t_MatrixRotate(&gHubcap.Position);\n", "\t_MatrixRotateM(&cp->hd.where, &gHubcap.Position); /*d2x*/\n")
    P('Game/C/denting.c', "\t\tSetRotMatrix(&inv_camera_matrix);\n\n\t\t_MatrixRotate(&Position);\n", "\t\t_MatrixRotateM(&inv_camera_matrix, &Position); /*d2x*/\n")
    P('Game/C/shadow.c', "\tSetRotMatrix(&cp->hd.where);\n\n\ttrack = 0;", "\t/*d2x*/\n\n\ttrack = 0;")
    P('Game/C/shadow.c', "\t\t_MatrixRotate(&WheelPos);\n\n\t\tWheelPos.vx += CarPos.vx;", "\t\t_MatrixRotateM(&cp->hd.where, &WheelPos); /*d2x*/\n\n\t\tWheelPos.vx += CarPos.vx;")
    P('Game/C/camera.c', "\t\t\tSetRotMatrix(&cp->hd.drawCarMat);\n\t\t\t_MatrixRotate(&viewer_position);\n", "\t\t\t_MatrixRotateM(&cp->hd.drawCarMat, &viewer_position); /*d2x*/\n")
    P('Game/C/debris.c',
      "\t\t\tif (j == 1)\n\t\t\t\tSetRotMatrix(&leaf_mat);\n\t\t\telse\n\t\t\t\tSetRotMatrix(&debris_mat);\n\n\t\t\ttemptri = *debris_data[j];\n\n\t\t\t_MatrixRotate((VECTOR *)&temptri.v0);\n\t\t\t_MatrixRotate((VECTOR *)&temptri.v1);\n\t\t\t_MatrixRotate((VECTOR *)&temptri.v2);\n",
      "\t\t\t/*d2x*/ const MATRIX *rotm = (j == 1) ? &leaf_mat : &debris_mat;\n\n\t\t\ttemptri = *debris_data[j];\n\n\t\t\t_MatrixRotateM(rotm, (VECTOR *)&temptri.v0);\n\t\t\t_MatrixRotateM(rotm, (VECTOR *)&temptri.v1);\n\t\t\t_MatrixRotateM(rotm, (VECTOR *)&temptri.v2);\n")
    P('Game/C/drivinggames.c', "\td2x_SetRotMatrix(&inv_camera_matrix);\n\n\t_MatrixRotate(&pos);\n\tRenderModel(gTrailblazerConeModel", "\t_MatrixRotateM(&inv_camera_matrix, &pos); /*d2x*/\n\tRenderModel(gTrailblazerConeModel")
    P('Game/C/event.c', "\n\t\t\t\t\t\t\t\td2x_SetRotMatrix(&inv_camera_matrix);\n\n\t\t\t\t\t\t\t\t_MatrixRotate(&pos);\n", "\n\t\t\t\t\t\t\t\t_MatrixRotateM(&inv_camera_matrix, &pos); /*d2x*/\n")
    P('Game/C/event.c', "\n\t\t\t\t\t\t\t\t\t\td2x_SetRotMatrix(&inv_camera_matrix);\n\n\t\t\t\t\t\t\t\t\t\t_MatrixRotate(&pos);\n", "\n\t\t\t\t\t\t\t\t\t\t_MatrixRotateM(&inv_camera_matrix, &pos); /*d2x*/\n")
    # camera local (matriz + translacao do chamador) em vez do estado global
    P('Game/C/targets.c', "\td2x_SetRotMatrix(&identity);\n\td2x_SetTransVector(&tempVec);\n\n\tnumTris", "\t/*d2x*/\n\n\tnumTris")
    P('Game/C/targets.c', "/*d2x-tg*/ D2XCam tgc; d2x_cam(&tgc);", "/*d2x-tg*/ D2XCam tgc; d2x_cam_mv(&tgc, &identity, &tempVec);")
    P('Game/C/targets.c', "\td2x_SetRotMatrix(&identity);\n\td2x_SetTransVector(&dummy);\n\t/*d2x-zn*/ D2XCam zcam; d2x_cam(&zcam);", "\t/*d2x-zn*/ D2XCam zcam; d2x_cam_mv(&zcam, &identity, &dummy);")
    P('Game/C/sky.c', "\td2x_SetRotMatrix(&inv_camera_matrix);\n\td2x_SetTransVector(&dummy);\n\n\t/*d2x-sf*/ D2XCam scam; d2x_cam(&scam);", "\t/*d2x-sf*/ D2XCam scam; d2x_cam_mv(&scam, &inv_camera_matrix, &dummy);")
    P('Game/C/event.c', "\td2x_SetRotMatrix(&inv_camera_matrix);\n\td2x_SetTransVector(&dummy);\n\n\t/*d2x-rt*/ D2XCam rcam; d2x_cam(&rcam);", "\t/*d2x-rt*/ D2XCam rcam; d2x_cam_mv(&rcam, &inv_camera_matrix, &dummy);")
    P('Game/C/job_fx.c', "\tApply_Inv_CameraMatrix(&v);\n\td2x_SetTransVector(&v);\n", "\tApply_Inv_CameraMatrix(&v); /*d2x*/\n")
    P('Game/C/job_fx.c', "\t\tMulMatrix0(&inv_camera_matrix, &SS, &workmatrix);\n\n\t\td2x_SetRotMatrix(&workmatrix);\n", "\t\tMulMatrix0(&inv_camera_matrix, &SS, &workmatrix); /*d2x*/\n")
    P('Game/C/job_fx.c', "\t\tMulMatrix0(&inv_camera_matrix, &SS, &workmatrix);\n\t\td2x_SetRotMatrix(&workmatrix);\n", "\t\tMulMatrix0(&inv_camera_matrix, &SS, &workmatrix); /*d2x2*/\n")
    P('Game/C/job_fx.c', "for (j = 0; j < 12; j++)\n\t\t{\n\t\t\tpoly = (POLY_FT4*)current->primptr;\n\n\t\t\t/*d2x-ex*/ D2XCam jc; d2x_cam(&jc);", "for (j = 0; j < 12; j++)\n\t\t{\n\t\t\tpoly = (POLY_FT4*)current->primptr;\n\n\t\t\t/*d2x-ex*/ D2XCam jc; d2x_cam_mv(&jc, &workmatrix, &v);")
    P('Game/C/job_fx.c', "for (j = 0; j < 8; j++)\n\t\t{\n\t\t\tpoly = (POLY_FT4 *)current->primptr;\n\n\t\t\t/*d2x-ex*/ D2XCam jc; d2x_cam(&jc);", "for (j = 0; j < 8; j++)\n\t\t{\n\t\t\tpoly = (POLY_FT4 *)current->primptr;\n\n\t\t\t/*d2x-ex*/ D2XCam jc; d2x_cam_mv(&jc, &workmatrix, &v);")
    # ceu: PlotHorizonMDL recebe a camera como parametro
    P('Game/C/sky.c', "void PlotHorizonMDL(MODEL* model, int horizontaboffset, RGB16* skycolor)\n{", "void PlotHorizonMDL(MODEL* model, int horizontaboffset, RGB16* skycolor, const D2XCam* hcamp /*d2x-hz*/)\n{")
    P('Game/C/sky.c', "\tD2XCam hcam; d2x_cam(&hcam);\n", "\tD2XCam hcam = *hcamp;\n")
    P('Game/C/sky.c', "\td2x_SetRotMatrix(&inv_camera_matrix);\n\td2x_SetTransVector(&skyOfs);\n", "\tD2XCam skycam; d2x_cam_mv(&skycam, &inv_camera_matrix, &skyOfs); /*d2x-hz*/\n")
    R('Game/C/sky.c', r'(PlotHorizonMDL\(modelpointers\[\d\], HorizonLookup\[GameLevel\]\[\d\], &skycolor)\)', r'\1, &skycam)')

    # D2-B8 item 3 (lote 2): rodas com camera como parametro; Set redundantes antes de InitFXPos (que carrega a propria matriz); ComputeCarLightingLevels sem SetRotMatrix morto
    P('Game/C/cars.c', "\tInvertMatrix(&cp->hd.where, &scratchPadMat);\n\tSetRotMatrix(&scratchPadMat);\n", "\tInvertMatrix(&cp->hd.where, &scratchPadMat); /*d2x*/\n")
    P('Game/C/cars.c', "void DrawWheelObject(MODEL* model, SVECTOR* verts, int transparent, int wheelnum)\n{", "void DrawWheelObject(MODEL* model, SVECTOR* verts, int transparent, int wheelnum, const D2XCam* wcamp /*d2x-wc*/)\n{")
    P('Game/C/cars.c', "\tD2XCam wcam; d2x_cam(&wcam);\n", "\tD2XCam wcam = *wcamp; /*d2x-wc*/\n")
    P('Game/C/cars.c',
      "\t\td2x_SetRotMatrix(RearMatrix);\n\t\td2x_ldv0(&sWheelPos);\n\n\t\td2x_rtv0();\n\n\t\td2x_stlvl(&WheelPos);\n\n\t\tWheelPos.vx += pos->vx;\n\t\tWheelPos.vy += pos->vy;\n\t\tWheelPos.vz += pos->vz;\n\n\t\td2x_SetTransVector(&WheelPos);\n\n\t\tif ((wheelnum & 1) == 0) \n\t\t{\n\t\t\td2x_SetRotMatrix(&FrontMatrix);\n\t\t}\n\n\t\tDrawWheelObject(model, VertPtr, TransparentObject, wheelnum);\n",
      "\t\t/*d2x-wc*/ SVECTOR wrot; d2x_rt_sv(RearMatrix, &sWheelPos, &wrot);\n\t\tWheelPos.vx = wrot.vx; WheelPos.vy = wrot.vy; WheelPos.vz = wrot.vz;\n\n\t\tWheelPos.vx += pos->vx;\n\t\tWheelPos.vy += pos->vy;\n\t\tWheelPos.vz += pos->vz;\n\n\t\tD2XCam wcam_; d2x_cam_mv(&wcam_, ((wheelnum & 1) == 0) ? &FrontMatrix : RearMatrix, &WheelPos);\n\n\t\tDrawWheelObject(model, VertPtr, TransparentObject, wheelnum, &wcam_);\n")
    R('Game/C/cosmetic.c', r'\t\td2x_SetRotMatrix\(cp->hd\.drawCarMat\.m\);\r?\n\r?\n(\t\tInitFXPos)', r'\t\t/*d2x*/\n\n\1')
    R('Game/C/cosmetic.c', r'\t\tSetRotMatrix\(&\(cp->hd\)\.drawCarMat\);\r?\n(\t\tInitFXPos)', r'\t\t/*d2x*/\n\1')
    P('Game/C/debris.c', "\td2x_SetRotMatrix(&cp->hd.drawCarMat);\n\n\tv1l.vx = cp->hd.where.t[0] - camera_position.vx;", "\t/*d2x*/\n\n\tv1l.vx = cp->hd.where.t[0] - camera_position.vx;")

    # D2-B8 item 3 (lote 3): mapa (overmap.c) com matriz/translacao proprias do arquivo (d2_ovMat/d2_ovTr) em vez do estado global; RotTrans vira d2x_rtv_pos
    P('Game/C/overmap.c', "void WorldToFullscreenMap2(VECTOR * in, VECTOR * out);\n", "void WorldToFullscreenMap2(VECTOR * in, VECTOR * out);\nstatic MATRIX d2_ovMat; static VECTOR d2_ovTr; /*d2x-ov*/\n")
    P('Game/C/overmap.c', "\td2x_SetRotMatrix(&map_matrix);\n\td2x_SetTransVector(&translate);\n\n\tMeshWidth", "\td2_ovMat = map_matrix; d2_ovTr = translate; /*d2x-ov*/\n\n\tMeshWidth")
    P('Game/C/overmap.c', "\td2x_SetRotMatrix(&map_matrix);\n\td2x_SetTransVector(&translate);\n}", "\td2_ovMat = map_matrix; d2_ovTr = translate; /*d2x-ov*/\n}")
    P('Game/C/overmap.c', "\td2x_SetRotMatrix(&tempMatrix);\n\td2x_SetTransMatrix(&tempMatrix);\n", "\td2_ovMat = tempMatrix; d2_ovTr.vx = tempMatrix.t[0]; d2_ovTr.vy = tempMatrix.t[1]; d2_ovTr.vz = tempMatrix.t[2]; /*d2x-ov*/\n")
    for _a, _b in (('&MapMesh[i][j], &MapMeshO[i][j]', 'MapMesh'), ('&mesh[count], &meshO[count]', 'mesh'), ('&tempVector, pOverheadMapPosition', 'tv'), ('&pos, out', 'pos')):
        P('Game/C/overmap.c', "RotTrans(" + _a + ", &flag);", "d2x_rtv_pos(&d2_ovMat, &d2_ovTr, " + _a + "); flag = 0; /*d2x-ov*/")

    # D2-B8 item 3 (lote 4): rotacao de ponto pela matriz da tabela direto (d2x_rt_sv), sem SetRotMatrix/ldv0/rtv0/stsv
    R('Game/C/debris.c', r'\t\td2x_SetRotMatrix\(&matrixtable\[angle\]\);\r?\n\t\td2x_ldv0\(&pos\);\r?\n\r?\n\t\td2x_rtv0\(\);\r?\n\r?\n\t\td2x_stsv\(&pos\);\r?\n', '\t\td2x_rt_sv((const MATRIX *)&matrixtable[angle], &pos, &pos); /*d2x*/\n')
    P('Game/C/motion_c.c', "\t\td2x_SetRotMatrix(&matrixtable[((pPed->dir.vy) / 64) & 0x3F]);\n\n\t\td2x_ldv0(vert1);\n\t\td2x_rtv0();\n\n\t\td2x_stsv(&headpos);\n", "\t\td2x_rt_sv((const MATRIX *)&matrixtable[((pPed->dir.vy) / 64) & 0x3F], vert1, &headpos); /*d2x*/\n")

    # D2-B8 item 3 (lote 6): D2XCam explicita para a cadeia de predios/chao (DrawAllBuildings, DrawTILES) e RenderModel.
    # d2_drawcam aponta a camera local enquanto o desenho dura (nullptr = ainda le o estado antigo d2xf). Apply_InvCamera* preenche a camera.
    P('Game/ASM/rndrasm.h', "extern int Apply_InvCameraMatrixAndSetMatrix(VECTOR_NOPAD* pos, MATRIX2* mtx);",
      "extern int Apply_InvCameraMatrixAndSetMatrix(VECTOR_NOPAD* pos, MATRIX2* mtx, D2XCam* cam = 0); /*d2x-c6*/")
    R('Game/ASM/rndrasm.h', r'extern int Apply_InvCameraMatrixSetTrans\(VECTOR_NOPAD\* pos\);', 'struct D2XCam;\nextern int Apply_InvCameraMatrixSetTrans(VECTOR_NOPAD* pos, D2XCam* cam = 0); /*d2x-c6*/')
    P('Game/ASM/rndrasm.c', "int Apply_InvCameraMatrixSetTrans(VECTOR_NOPAD* pos)\n", "int Apply_InvCameraMatrixSetTrans(VECTOR_NOPAD* pos, D2XCam* cam)\n")
    P('Game/ASM/rndrasm.c', "int Apply_InvCameraMatrixAndSetMatrix(VECTOR_NOPAD* pos, MATRIX2* mtx)\n", "int Apply_InvCameraMatrixAndSetMatrix(VECTOR_NOPAD* pos, MATRIX2* mtx, D2XCam* cam)\n")
    P('Game/ASM/rndrasm.c', "\td2x_SetTransVector(&vec);\n\n\tif (vec.vx >> 1 < 0)", "\tif (cam) d2x_cam_set_tr(cam, &vec); else d2x_SetTransVector(&vec); /*d2x-c9*/\n\n\tif (vec.vx >> 1 < 0)")
    P('Game/ASM/rndrasm.c', "\td2x_SetRotMatrix(mtx);\n\td2x_SetTransVector(&vec);\n", "\tif (cam) { d2x_cam_set_rot(cam, mtx); d2x_cam_set_tr(cam, &vec); } else { d2x_SetRotMatrix(mtx); d2x_SetTransVector(&vec); } /*d2x-c9*/\n")
    # DrawAllBuildings
    P('Game/C/draw.c', "\tprev_mat = -1;\n\t\n\tfor (i = 0; i < 8; i++)", "\tprev_mat = -1;\n\tD2XCam bcam; d2x_cam_vp(&bcam); d2_drawcam = &bcam; /*d2x-c9*/\n\t\n\tfor (i = 0; i < 8; i++)")
    P('Game/C/draw.c', "\t\t\tZ = Apply_InvCameraMatrixSetTrans(&cop->pos);\n\t\t}\n\t\telse\n\t\t{\n\t\t\tZ = Apply_InvCameraMatrixAndSetMatrix(&cop->pos, &CompoundMatrix[prev_mat = mat]);",
      "\t\t\tZ = Apply_InvCameraMatrixSetTrans(&cop->pos, &bcam);\n\t\t}\n\t\telse\n\t\t{\n\t\t\tZ = Apply_InvCameraMatrixAndSetMatrix(&cop->pos, &CompoundMatrix[prev_mat = mat], &bcam);")
    P('Game/C/draw.c', "d2_t3d_queue_building(t3dIdx, cop->yang, Z, d2xf.tr[0], d2xf.tr[1], d2xf.tr[2]);", "d2_t3d_queue_building(t3dIdx, cop->yang, Z, (int)(bcam.tx >> 12), (int)(bcam.ty >> 12), (int)(bcam.tz >> 12));")
    P('Game/C/draw.c', "\t// advance primitive buffer\n\tcurrent->primptr = plotContext.primptr;\n#ifdef D2_RSP_PROJ\n\td2_vp_use(0);\n#endif\n\n\treturn 0;", "\t// advance primitive buffer\n\tcurrent->primptr = plotContext.primptr;\n#ifdef D2_RSP_PROJ\n\td2_vp_use(0);\n#endif\n\td2_drawcam = 0; /*d2x-c6*/\n\n\treturn 0;")
    # DrawTILES
    P('Game/C/tile.c', "\tprevious_matrix = -1;\n\n\tif (gWeather - 1U < 2)", "\tprevious_matrix = -1;\n\tD2XCam dtcam; d2x_cam_vp(&dtcam); d2_drawcam = &dtcam; /*d2x-c9*/\n\n\tif (gWeather - 1U < 2)")
    P('Game/C/tile.c', "Z = Apply_InvCameraMatrixSetTrans((VECTOR_NOPAD *)plotContext.scribble);", "Z = Apply_InvCameraMatrixSetTrans((VECTOR_NOPAD *)plotContext.scribble, &dtcam);")
    P('Game/C/tile.c', "Z = Apply_InvCameraMatrixAndSetMatrix((VECTOR_NOPAD *)plotContext.scribble, &CompoundMatrix[previous_matrix = yang]);", "Z = Apply_InvCameraMatrixAndSetMatrix((VECTOR_NOPAD *)plotContext.scribble, &CompoundMatrix[previous_matrix = yang], &dtcam);")
    P('Game/C/tile.c', "d2_t3d_queue_tile(t3dIdx, yang, Z, d2xf.tr[0], d2xf.tr[1], d2xf.tr[2]);", "d2_t3d_queue_tile(t3dIdx, yang, Z, (int)(dtcam.tx >> 12), (int)(dtcam.ty >> 12), (int)(dtcam.tz >> 12));")
    P('Game/C/tile.c', "#endif // DYNAMIC_LIGHTING\n\t\t}\n\t}\n\tcurrent->primptr = plotContext.primptr;\n}", "#endif // DYNAMIC_LIGHTING\n\t\t}\n\t}\n\tcurrent->primptr = plotContext.primptr;\n\td2_drawcam = 0; /*d2x-c6*/\n}")
    # RenderModel
    R('Game/C/draw.c', r'(void RenderModel\(MODEL\* model, MATRIX\* matrix, VECTOR\* pos, int zBias, int flags, int subdiv, int nrot\)\r?\n\{\r?\n\tint i;\r?\n)(?!\tD2XCam rcam)',
      r'\1\tD2XCam rcam; /*d2x-c6*/\n')
    R('Game/C/draw.c', r'(\t\t(?:gte_|d2x_)?SetRotMatrix\(&comb\);\r?\n)(\t\}\r?\n\r?\n\tzBias /= 8;)', r'\1\t\td2x_cam_rt(&rcam, &comb, (const int *)pos); /*d2x-c6*/\n\t}\n\telse d2x_cam(&rcam);\n\td2_drawcam = &rcam;\n\n\tzBias /= 8;')
    P('Game/C/draw.c', "\t\tPlotModelSubdivNxN(model, nrot, &plotContext, subdiv);\n\t}\n\n\t// advance primitive buffer\n\tcurrent->primptr = plotContext.primptr;\n}", "\t\tPlotModelSubdivNxN(model, nrot, &plotContext, subdiv);\n\t}\n\n\t// advance primitive buffer\n\tcurrent->primptr = plotContext.primptr;\n\td2_drawcam = 0; /*d2x-c6*/\n}")

    # D2-B8 item 3 (lote 7): camera explicita em DrawSprites (face_camera / shadowMatrix) e PlaceShadowForCar
    P('Game/C/draw.c', "\tplotContext.current = current;\n\n\tlist = sprites;\n\tnumShadows = 0;\n", "\tplotContext.current = current;\n\tD2XCam scam; d2x_cam_vp(&scam); d2_drawcam = &scam; /*d2x-c9*/\n\n\tlist = sprites;\n\tnumShadows = 0;\n")
    P('Game/C/draw.c', "z = Apply_InvCameraMatrixAndSetMatrix((VECTOR_NOPAD*)plotContext.scribble, (MATRIX2*)&face_camera);", "z = Apply_InvCameraMatrixAndSetMatrix((VECTOR_NOPAD*)plotContext.scribble, (MATRIX2*)&face_camera, &scam);")
    P('Game/C/draw.c', "\t\t\td2x_SetRotMatrix(&shadowMatrix);\n\n\t\t\taddSubdivSpriteShadow", "\t\t\td2x_SetRotMatrix(&shadowMatrix);\n\t\t\td2x_cam_set_rot(&scam, &shadowMatrix); /*d2x-c7*/\n\n\t\t\taddSubdivSpriteShadow")
    P('Game/C/draw.c', "\t\t\td2x_SetRotMatrix(&face_camera);\n\n\t\t\tnumShadows++;", "\t\t\td2x_SetRotMatrix(&face_camera);\n\t\t\td2x_cam_set_rot(&scam, &face_camera); /*d2x-c7*/\n\n\t\t\tnumShadows++;")
    P('Game/C/draw.c', "\t\t\tnumShadows++;\n\t\t}\n\t}\n\tcurrent->primptr = plotContext.primptr;\n}", "\t\t\tnumShadows++;\n\t\t}\n\t}\n\tcurrent->primptr = plotContext.primptr;\n\td2_drawcam = 0; /*d2x-c7*/\n}")
    P('Game/C/shadow.c', "\td2x_SetTransVector(&dummy);\n\td2x_SetRotMatrix(&inv_camera_matrix);\n\n\tplotContext.primptr = current->primptr;", "\td2x_SetTransVector(&dummy);\n\td2x_SetRotMatrix(&inv_camera_matrix);\n\tD2XCam shcam; d2x_cam_rt(&shcam, &inv_camera_matrix, (const int *)&dummy); d2_drawcam = &shcam; /*d2x-c7*/\n\n\tplotContext.primptr = current->primptr;")
    P('Game/C/shadow.c', "\tdrawMesh((MVERTEX(*)[5][5])subdivVerts, subdiv, subdiv, &plotContext);\n\n\tcurrent->primptr = plotContext.primptr;\n}", "\tdrawMesh((MVERTEX(*)[5][5])subdivVerts, subdiv, subdiv, &plotContext);\n\td2_drawcam = 0; /*d2x-c7*/\n\n\tcurrent->primptr = plotContext.primptr;\n}")

    # D2-B8 item 3 (lote 8): carros (DrawCarObject -> plotCarPoly*), DisplayDebris com camera como parametro, InitFXPos sem estado
    P('Game/C/cars.c', "\td2x_SetTransVector(&modelLocation);\n\n\tplotNewCarModel(car, palette);\n}", "\td2x_SetTransVector(&modelLocation);\n\tD2XCam ccam; d2x_cam_rt(&ccam, matrix, (const int *)&modelLocation); d2_drawcam = &ccam; /*d2x-c8*/\n\n\tplotNewCarModel(car, palette);\n\td2_drawcam = 0;\n}")
    P('Game/C/cars.c', "SVECTOR tmpPos; D2XCam lcam; d2x_cam(&lcam);", "SVECTOR tmpPos; D2XCam lcam; d2x_cam_get(&lcam); /*d2x-c8*/")
    P('Game/C/debris.c', "void DisplayDebris(DEBRIS *debris, char type)\n{", "void DisplayDebris(DEBRIS *debris, char type, const D2XCam *dcamp)\n{")
    P('Game/C/debris.c', "\t\tD2XCam dcam; d2x_cam(&dcam);\n\t\tint sx0, sy0, sx1, sy1, sx2, sy2, sx3, sy3; unsigned int sz0, sz1, sz2, sz3;\n\t\tD2X_PV(dcam, &v[0], sx0, sy0, sz0);", "\t\tconst D2XCam &dcam = *dcamp; /*d2x-c8*/\n\t\tint sx0, sy0, sx1, sy1, sx2, sy2, sx3, sy3; unsigned int sz0, sz1, sz2, sz3;\n\t\tD2X_PV(dcam, &v[0], sx0, sy0, sz0);")
    P('Game/C/debris.c', "\td2x_SetTransVector(&dummy);\n\n\tdb = debris;\n\ti = next_debris;", "\td2x_SetTransVector(&dummy);\n\tD2XCam hcam; d2x_cam_rt(&hcam, &inv_camera_matrix, (const int *)&dummy); /*d2x-c8*/\n\n\tdb = debris;\n\ti = next_debris;")
    P('Game/C/debris.c', "DisplayDebris(db, 0);", "DisplayDebris(db, 0, &hcam);")
    P('Game/C/debris.c', "DisplayDebris((DEBRIS *)lf, lf->type);", "DisplayDebris((DEBRIS *)lf, lf->type, &hcam);")
    R('Game/C/debris.c', r'(void InitFXPos\(VECTOR \*vec, SVECTOR \*svec, CAR_DATA \*cp\)\r?\n\{\r?\n)\tSVECTOR svectmp;\r?\n\r?\n\t(?:gte|d2x)_SetRotMatrix\(&cp->hd\.drawCarMat\);\r?\n\t(?:gte|d2x)_SetTransVector\(vec\);\r?\n\r?\n\t(?:gte|d2x)_ldv0\(svec\);\r?\n\r?\n\t(?:gte|d2x)_rtv0tr\(\);\r?\n\r?\n\t(?:gte|d2x)_stlvnl\(vec\);\r?\n',
      r'\1\td2x_rtv_pos(&cp->hd.drawCarMat, vec, svec, vec); /*d2x-c8*/\n')

    # D2-1b: FrustrumCheck/FrustrumCheck16 com o produto matriz de luz x vetor direto (sem LDSV/LLIR/STLVNL do modelo)
    for _fn, _rxargs, _args, _src in (('FrustrumCheck16', r'PACKED_CELL_OBJECT\* pcop, int bounding_sphere', 'PACKED_CELL_OBJECT* pcop, int bounding_sphere', '&pcop->pos'),
                                      ('FrustrumCheck', r'VECTOR\* pos, int bounding_sphere', 'VECTOR* pos, int bounding_sphere', 'pos')):
        R('Game/ASM/rndrasm.c',
          r'(?s)int ' + _fn + r'\(' + _rxargs + r'\)\r?\n\{(?!\r?\n\t/\*d2x-fc\*/).*?\r?\n\}\r?\n',
          'int ' + _fn + '(' + _args + ')\n{\n\t/*d2x-fc*/\n\tVECTOR_NOPAD result;\n\tSVECTOR local;\n\tVecSubtract(&local, ' + _src + ', &camera_position);\n\td2x_ll_sv(&local, (int*)&result);\n\tconst int ang = FRUSTUM_THRESHOLD - bounding_sphere;\n\treturn (ang <= result.vx && ang <= result.vy && ang <= result.vz) ? 0 : -1;\n}\n')

    # blocos que uma versao anterior deste patch tinha apenas desativado com #if 0
    R('PsyCross/src/psx/LIBGTE.C', r'#if 0 /\*d2x\*/\r?\n.*?\r?\n\}\r?\n#endif\r?\n', '', re.S)
    for _fn in ('PushMatrix', 'PopMatrix', 'RotTransSV', 'RotTransPers3', 'RotTransPers4', 'NormalColor', 'NormalColor3',
                'NormalColorDpq', 'NormalColorCol', 'NormalColorCol3', 'DpqColor', 'ColorDpq', 'ColorCol', 'NormalClip',
                'LocalLight', 'RotAverageNclip4', 'MulMatrix', 'MulMatrix2', 'SetBackColor', 'SetFarColor', 'ApplyMatrixLV',
                'CompMatrix', 'CompMatrixLV', 'SetDQA', 'SetDQB', 'SetFogNear', 'SetFogNearFar'):
        R('PsyCross/src/psx/LIBGTE.C',
          r'(?m)^((?:MATRIX\*|VECTOR\*|SVECTOR\*|int|void)[ \t]+' + _fn + r'\([^\n]*\)\r?\n\{.*?\r?\n\}\r?\n)',
          '', re.S)

    # ---------------- lote 2 (D2-1h..): projecao direta, sem o modelo de registradores (V0..V2/SXY/SZ/MAC) ----------------
    def PG(path, old, new):
        """troca 'old' (escrito com os nomes d2x_; casa tambem gte_) por 'new', tolerando CRLF"""
        rx = re.escape(old).replace('d2x_', '(?:gte|d2x)_').replace('\\\n', '\\r?\\n')
        R(path, rx, lambda m: new)

    # DisplayDebris (lixo/estilhacos): 3 vertices + o 4o, direto
    PG('Game/C/debris.c',
       "\t\td2x_ldv3(&v[0], &v[1], &v[2]);\n\t\td2x_rtpt();\n\n\t\tif (type - 1U < 2)",
       "\t\t/*d2x-dd*/\n\t\tD2XCam dcam; d2x_cam(&dcam);\n\t\tint sx0, sy0, sx1, sy1, sx2, sy2, sx3, sy3; unsigned int sz0, sz1, sz2, sz3;\n\t\tD2X_PV(dcam, &v[0], sx0, sy0, sz0); D2X_PV(dcam, &v[1], sx1, sy1, sz1); D2X_PV(dcam, &v[2], sx2, sy2, sz2);\n\n\t\tif (type - 1U < 2)")
    PG('Game/C/debris.c',
       "\t\t\td2x_stsxy3(&poly1->x0, &poly1->x1, &poly1->x2);\n\t\t\td2x_stsz(&z);\n\n\t\t\tif (z > 223)\n\t\t\t{\n\t\t\t\t*(ushort*)&poly1->u0 = *(ushort*)&litter_texture",
       "\t\t\tpoly1->x0 = (short)sx0; poly1->y0 = (short)sy0; poly1->x1 = (short)sx1; poly1->y1 = (short)sy1; poly1->x2 = (short)sx2; poly1->y2 = (short)sy2;\n\t\t\tz = (int)sz2;\n\n\t\t\tif (z > 223)\n\t\t\t{\n\t\t\t\t*(ushort*)&poly1->u0 = *(ushort*)&litter_texture")
    PG('Game/C/debris.c',
       "\t\t\t\td2x_ldv0(&v[3]);\n\t\t\t\td2x_rtps();\n\n\t\t\t\td2x_stsxy(&poly1->x3);",
       "\t\t\t\tD2X_PV(dcam, &v[3], sx3, sy3, sz3);\n\n\t\t\t\tpoly1->x3 = (short)sx3; poly1->y3 = (short)sy3;")
    PG('Game/C/debris.c',
       "\t\t\td2x_stsxy3(&poly->x0, &poly->x1, &poly->x2);\n\t\t\td2x_stsz(&z);\n\n\t\t\tif (z > 223)\n\t\t\t{\n\t\t\t\t*(ushort*)&poly->u0 = *(ushort*)&debris_texture",
       "\t\t\tpoly->x0 = (short)sx0; poly->y0 = (short)sy0; poly->x1 = (short)sx1; poly->y1 = (short)sy1; poly->x2 = (short)sx2; poly->y2 = (short)sy2;\n\t\t\tz = (int)sz2;\n\n\t\t\tif (z > 223)\n\t\t\t{\n\t\t\t\t*(ushort*)&poly->u0 = *(ushort*)&debris_texture")

    # DrawWheelObject: 4 vertices, NCLIP e OTZ diretos
    PG('Game/C/cars.c',
       "\t\td2x_ldv3(&verts[src->v0], &verts[src->v1], &verts[src->v2]);\n\n\t\td2x_rtpt();\n\t\td2x_nclip();\n\n\t\td2x_stopz(&Z);\n\t\td2x_stsxy0(&poly->x0);\n\n\t\td2x_ldv0(&verts[src->v3]);\n\n\t\td2x_rtps();\n\t\td2x_avsz4();\n\n\t\td2x_stotz(&otZ);\n",
       "\t\t/*d2x-wh*/\n\t\tint wx0, wy0, wx1, wy1, wx2, wy2, wx3, wy3; unsigned int wz0, wz1, wz2, wz3;\n\t\tD2X_PV(wcam, &verts[src->v0], wx0, wy0, wz0); D2X_PV(wcam, &verts[src->v1], wx1, wy1, wz1); D2X_PV(wcam, &verts[src->v2], wx2, wy2, wz2);\n\t\tZ = d2x_nclip_xy(wx0, wy0, wx1, wy1, wx2, wy2);\n\t\tpoly->x0 = (short)wx0; poly->y0 = (short)wy0;\n\t\tD2X_PV(wcam, &verts[src->v3], wx3, wy3, wz3);\n\t\totZ = d2x_otz4(wz0, wz1, wz2, wz3);\n")
    PG('Game/C/cars.c',
       "\t\t\td2x_stsxy3(&poly->x1, &poly->x3, &poly->x2);\n\n\t\t\t*(u_short*)&poly->u0 = *(u_short*)&src->uv0;",
       "\t\t\tpoly->x1 = (short)wx1; poly->y1 = (short)wy1; poly->x3 = (short)wx2; poly->y3 = (short)wy2; poly->x2 = (short)wx3; poly->y2 = (short)wy3;\n\n\t\t\t*(u_short*)&poly->u0 = *(u_short*)&src->uv0;")
    PG('Game/C/cars.c',
       "\ti = model->num_polys;\n\n\twhile (i-- != -1)\n\t{\n\t\t/*d2x-wh*/",
       "\ti = model->num_polys;\n\tD2XCam wcam; d2x_cam(&wcam);\n\n\twhile (i-- != -1)\n\t{\n\t\t/*d2x-wh*/")

    # DrawCarObject: posicao do modelo = M * cog + pos, direto
    PG('Game/C/cars.c',
       "\td2x_SetRotMatrix(matrix);\n\td2x_SetTransVector(pos);\n\n\td2x_ldv0(&cog);\n\n\td2x_rtv0tr();\n\n\td2x_stlvnl(&modelLocation);\n\n\td2x_SetTransVector(&modelLocation);\n",
       "\t/*d2x-co*/\n\td2x_SetRotMatrix(matrix);\n\td2x_rtv_pos(matrix, pos, &cog, &modelLocation);\n\td2x_SetTransVector(&modelLocation);\n")

    # PlotHorizonMDL: projecao do horizonte, direta
    PG('Game/C/sky.c',
       "\t\td2x_ldv3(verts, verts+1, verts+2);\n\t\td2x_rtpt();\n\t\td2x_stsxy3(dv, dv+1, dv+2);\n\n\t\tif(count == 15)\n\t\t\td2x_stszotz(&z);\n",
       "\t\t/*d2x-hz*/\n\t\t{ int hx0, hy0, hx1, hy1, hx2, hy2; unsigned int hz0, hz1, hz2;\n\t\tD2X_PV(hcam, verts, hx0, hy0, hz0); D2X_PV(hcam, verts+1, hx1, hy1, hz1); D2X_PV(hcam, verts+2, hx2, hy2, hz2);\n\t\tdv[0].vx = (short)hx0; dv[0].vy = (short)hy0; dv[1].vx = (short)hx1; dv[1].vy = (short)hy1; dv[2].vx = (short)hx2; dv[2].vy = (short)hy2;\n\t\tif(count == 15)\n\t\t\tz = (int)(hz2 >> 2); }\n")
    PG('Game/C/sky.c',
       "\tz = -1;\n\tverts = GET_MODEL_DATA(SVECTOR, model, vertices);\n\tdv = scratchPad_skyVertices;",
       "\tz = -1;\n\tD2XCam hcam; d2x_cam(&hcam);\n\tverts = GET_MODEL_DATA(SVECTOR, model, vertices);\n\tdv = scratchPad_skyVertices;")

    # sQuad (brilho de semaforo/luz): projecao direta dos 4 vertices
    PG('Game/C/shadow.c',
       "\t\td2x_ldv3(v0, v1, v3);\n\t\td2x_rtpt();\n\n\t\tsetPolyG4(poly);\n\t\tsetSemiTrans(poly, 1);\n\n\t\td2x_stsxy3(&poly->x0, &poly->x1, &poly->x2);\n\t\td2x_stsz3(&z[0], &z[1], &z[2]);\n\n\t\td2x_ldv0(v2);\n\t\td2x_rtps();\n\n\t\td2x_stsxy(&poly->x3);\n\t\td2x_stsz(&z[3]);\n",
       "\t\t/*d2x-sq*/\n\t\tsetPolyG4(poly);\n\t\tsetSemiTrans(poly, 1);\n\t\t{ D2XCam sqc; d2x_cam(&sqc); int sx0, sy0, sx1, sy1, sx2, sy2, sx3, sy3; unsigned int sz0, sz1, sz2, sz3;\n\t\tD2X_PV(sqc, v0, sx0, sy0, sz0); D2X_PV(sqc, v1, sx1, sy1, sz1); D2X_PV(sqc, v3, sx2, sy2, sz2); D2X_PV(sqc, v2, sx3, sy3, sz3);\n\t\tpoly->x0 = sx0; poly->y0 = sy0; poly->x1 = sx1; poly->y1 = sy1; poly->x2 = sx2; poly->y2 = sy2; poly->x3 = sx3; poly->y3 = sy3;\n\t\tz[0] = sz0; z[1] = sz1; z[2] = sz2; z[3] = sz3; }\n")

    # D2-1j: ShowFlare + 3 funcoes de brilho/luz (quad FT4 de 4 vertices): projecao direta, sem V0..V2/SXY/SZ/MAC
    def PGW(path, old, new):
        """como PG, mas tolera qualquer espaco/linha em branco entre as instrucoes"""
        toks = [t.strip() for t in old.split('\n') if t.strip()]
        rx = r'\s*'.join(re.escape(t) for t in toks).replace('d2x_', '(?:gte|d2x)_')
        R(path, rx, lambda m: new)
    _DECL = ("/*d2x-fl*/ D2XCam fcam; d2x_cam(&fcam); int sx0, sy0, sx1, sy1, sx2, sy2, sx3, sy3; unsigned int sz0, sz1, sz2, sz3;\n"
             "\tD2X_PV(fcam, &vert[0], sx0, sy0, sz0); D2X_PV(fcam, &vert[1], sx1, sy1, sz1); D2X_PV(fcam, &vert[2], sx2, sy2, sz2);\n")
    _ST = ("poly->x0 = (short)sx0; poly->y0 = (short)sy0; poly->x1 = (short)sx1; poly->y1 = (short)sy1; poly->x2 = (short)sx2; poly->y2 = (short)sy2;\n"
           "\tD2X_PV(fcam, &vert[3], sx3, sy3, sz3); poly->x3 = (short)sx3; poly->y3 = (short)sy3;\n")
    L3 = "d2x_ldv3(&vert[0], &vert[1], &vert[2]);\nd2x_rtpt();\n"
    PGW('Game/C/debris.c', L3 + "poly = (POLY_FT4*)current->primptr;\npoly->u0 = flare_texture.coords.u0;",
        "\t" + _DECL + "\tpoly = (POLY_FT4*)current->primptr;\n\tpoly->u0 = flare_texture.coords.u0;")
    PGW('Game/C/debris.c', "d2x_stsz(&z);\nif (z >> 3 > 39)", "z = (int)sz2;\n\tif (z >> 3 > 39)")
    PGW('Game/C/debris.c', L3 + "d2x_stsz(&z);\n// discard if too close", "\t" + _DECL + "\tz = (int)sz2;\n\t// discard if too close")
    PGW('Game/C/debris.c', L3 + "d2x_stsz(&z);\nif (z - 150 < 9851)", "\t" + _DECL + "\tz = (int)sz2;\n\tif (z - 150 < 9851)")
    PGW('Game/C/debris.c', L3 + "poly->u0 = (texture->coords).u0;", "\t" + _DECL + "\tpoly->u0 = (texture->coords).u0;")
    PGW('Game/C/debris.c', "d2x_stsxy3(&poly->x0, &poly->x1, &poly->x2);\nd2x_stsz(&z);\nif (z > 39)\n{\nd2x_ldv0(&vert[3]);\nd2x_rtps();",
        "poly->x0 = (short)sx0; poly->y0 = (short)sy0; poly->x1 = (short)sx1; poly->y1 = (short)sy1; poly->x2 = (short)sx2; poly->y2 = (short)sy2;\n\tz = (int)sz2;\n\tif (z > 39)\n\t{\n\t\tD2X_PV(fcam, &vert[3], sx3, sy3, sz3);")
    PGW('Game/C/debris.c', "z = 0;\nd2x_stsxy(&poly->x3);\naddPrim(current->ot + z, poly);",
        "z = 0;\n\t\tpoly->x3 = (short)sx3; poly->y3 = (short)sy3;\n\t\taddPrim(current->ot + z, poly);")
    PGW('Game/C/debris.c', L3 + "poly = (POLY_FT4*)current->primptr;\npoly->u0 = light_texture.coords.u0;",
        "\t" + _DECL + "\tpoly = (POLY_FT4*)current->primptr;\n\tpoly->u0 = light_texture.coords.u0;")
    PGW('Game/C/debris.c', "d2x_stsz(&z);\nif (z - 150 < 9851)", "z = (int)sz2;\n\tif (z - 150 < 9851)")
    PGW('Game/C/debris.c', "d2x_stsxy3(&poly->x0, &poly->x1, &poly->x2);\nd2x_ldv0(&vert[3]);\nd2x_rtps();\nd2x_stsxy(&poly->x3);", _ST)

    # D2-1k: DrawExplosion (globo de 2 x 3 vertices por passo): projecao direta
    PGW('Game/C/job_fx.c', "d2x_ldv3(&src[0], &src[1], &src[2]);\nd2x_rtpt();",
        "/*d2x-ex*/ D2XCam jc; d2x_cam(&jc); int jx0, jy0, jx1, jy1, jx2, jy2, jx3, jy3, jx4, jy4, jx5, jy5; unsigned int jz0, jz1, jz2, jz3, jz4, jz5;\n"
        "\t\t\tD2X_PV(jc, &src[0], jx0, jy0, jz0); D2X_PV(jc, &src[1], jx1, jy1, jz1); D2X_PV(jc, &src[2], jx2, jy2, jz2);")
    PGW('Game/C/job_fx.c', "d2x_stsxy3(&poly[0].x0, &poly[0].x1, &poly[0].x2);\nd2x_stsxy2(&poly[1].x0);\nd2x_stsz(&z);",
        "poly[0].x0 = (short)jx0; poly[0].y0 = (short)jy0; poly[0].x1 = (short)jx1; poly[0].y1 = (short)jy1; poly[0].x2 = (short)jx2; poly[0].y2 = (short)jy2;\n"
        "\t\t\tpoly[1].x0 = (short)jx2; poly[1].y0 = (short)jy2;\n\t\t\tz = (int)jz2;")
    PGW('Game/C/job_fx.c', "d2x_ldv3(&src[3], &src[4], &src[5]);\nd2x_rtpt();",
        "D2X_PV(jc, &src[3], jx3, jy3, jz3); D2X_PV(jc, &src[4], jx4, jy4, jz4); D2X_PV(jc, &src[5], jx5, jy5, jz5);")
    PGW('Game/C/job_fx.c', "d2x_stsxy3(&poly[1].x1, &poly[1].x2, &poly[1].x3);\nd2x_stsxy0(&poly[0].x3);",
        "poly[1].x1 = (short)jx3; poly[1].y1 = (short)jy3; poly[1].x2 = (short)jx4; poly[1].y2 = (short)jy4; poly[1].x3 = (short)jx5; poly[1].y3 = (short)jy5;\n"
        "\t\t\t\tpoly[0].x3 = (short)jx3; poly[0].y3 = (short)jy3;")

    # D2-1l: bones dos pedestres (DrawCiv): rtpt em 3 de 3 direto, sem SXY/SZ/MAC
    PGW('Game/C/motion_c.c', "d2x_ldv3(&srLerpData[0], &srLerpData[1], &srLerpData[2]);\nd2x_rtpt();\nd2x_stsz(&gCurrentZ);",
        "/*d2x-pd*/ D2XCam pcam; d2x_cam(&pcam); int pxy[3][2]; unsigned int pz[3];\n"
        "\tD2X_PV(pcam, &srLerpData[0], pxy[0][0], pxy[0][1], pz[0]); D2X_PV(pcam, &srLerpData[1], pxy[1][0], pxy[1][1], pz[1]); D2X_PV(pcam, &srLerpData[2], pxy[2][0], pxy[2][1], pz[2]);\n"
        "\tgCurrentZ = (int)pz[2];")
    PGW('Game/C/motion_c.c', "d2x_stsxy3(&sxyList[j], &sxyList[j+1], &sxyList[j+2]);\nd2x_stsz3(&szList[j], &szList[j+1], &szList[j+2]);",
        "sxyList[j].vx = (short)pxy[0][0]; sxyList[j].vy = (short)pxy[0][1]; sxyList[j+1].vx = (short)pxy[1][0]; sxyList[j+1].vy = (short)pxy[1][1]; sxyList[j+2].vx = (short)pxy[2][0]; sxyList[j+2].vy = (short)pxy[2][1];\n"
        "\t\t\tszList[j] = (int)pz[0]; szList[j+1] = (int)pz[1]; szList[j+2] = (int)pz[2];")
    PGW('Game/C/motion_c.c', "j += 3;\nd2x_ldv3(&srLerpData[j], &srLerpData[j+1], &srLerpData[j+2]);\nd2x_rtpt();",
        "j += 3;\n\t\t\tD2X_PV(pcam, &srLerpData[j], pxy[0][0], pxy[0][1], pz[0]); D2X_PV(pcam, &srLerpData[j+1], pxy[1][0], pxy[1][1], pz[1]); D2X_PV(pcam, &srLerpData[j+2], pxy[2][0], pxy[2][1], pz[2]);")

    # D2-1m: lens flare do sol/lua (sky.c): projecao direta, sem V0/SXY/SZ do modelo de registradores
    PGW('Game/C/sky.c', "if (gTimeOfDay == TIME_NIGHT)\n{\nd2x_ldv0(&moon_position[GameLevel]);\n}\nelse\n{\nd2x_ldv0(&sun_position[GameLevel]);\n}\nd2x_rtps();\nd2x_stsxy(&sun_pers_conv_position);\nd2x_stszotz(&flarez);",
        "/*d2x-sf*/ D2XCam scam; d2x_cam(&scam); int sfx, sfy; unsigned int sfz;\n\tD2X_PV(scam, (gTimeOfDay == TIME_NIGHT ? &moon_position[GameLevel] : &sun_position[GameLevel]), sfx, sfy, sfz);\n"
        "\tsun_pers_conv_position.vx = (short)sfx; sun_pers_conv_position.vy = (short)sfy; flarez = (int)(sfz >> 2);")

    # D2-1m: sombra da lua e seta 3D / zona de parada (targets.c): projecao direta
    PGW('Game/C/sky.c', "d2x_ldv0(&moon_shadow_position[GameLevel]);\nd2x_rtps();\nd2x_stsxy(&sun_pers_conv_position);",
        "D2X_PV(scam, &moon_shadow_position[GameLevel], sfx, sfy, sfz);\n\t\t\tsun_pers_conv_position.vx = (short)sfx; sun_pers_conv_position.vy = (short)sfy;")
    PGW('Game/C/targets.c',
        "if (invert == 0)\n{\nd2x_ldv3(&pVerts[tri_indices[0]], &pVerts[tri_indices[1]], &pVerts[tri_indices[2]]);\n}\nelse\n{\n"
        "temp.vx = pVerts[tri_indices[0]].vx;\ntemp.vy = -pVerts[tri_indices[0]].vy;\ntemp.vz = pVerts[tri_indices[0]].vz;\nd2x_ldv0(&temp);\n"
        "temp.vx = pVerts[tri_indices[1]].vx;\ntemp.vy = -pVerts[tri_indices[1]].vy;\ntemp.vz = pVerts[tri_indices[1]].vz;\nd2x_ldv1(&temp);\n"
        "temp.vx = pVerts[tri_indices[2]].vx;\ntemp.vy = -pVerts[tri_indices[2]].vy;\ntemp.vz = pVerts[tri_indices[2]].vz;\nd2x_ldv2(&temp);\n}\n"
        "tri_indices += 3;\nd2x_rtpt();",
        "/*d2x-tg*/ D2XCam tgc; d2x_cam(&tgc); int tgx[3], tgy[3], q; unsigned int tgz[3]; SVECTOR tgv[3];\n"
        "\t\tfor (q = 0; q < 3; q++) { tgv[q].vx = pVerts[tri_indices[q]].vx; tgv[q].vy = invert == 0 ? pVerts[tri_indices[q]].vy : -pVerts[tri_indices[q]].vy; tgv[q].vz = pVerts[tri_indices[q]].vz; D2X_PV(tgc, &tgv[q], tgx[q], tgy[q], tgz[q]); }\n"
        "\t\ttri_indices += 3;")
    PGW('Game/C/targets.c', "d2x_stsxy3(&poly->x0, &poly->x1, &poly->x2);\nd2x_stszotz(&z);",
        "poly->x0 = (short)tgx[0]; poly->y0 = (short)tgy[0]; poly->x1 = (short)tgx[1]; poly->y1 = (short)tgy[1]; poly->x2 = (short)tgx[2]; poly->y2 = (short)tgy[2];\n\t\tz = (int)(tgz[2] >> 2);")
    PGW('Game/C/targets.c', "RotTransPers(&temp, pOut, &p, &flag);",
        "{ int zx, zy; D2X_PV(zcam, &temp, zx, zy, zsz); ((short*)pOut)[0] = (short)zx; ((short*)pOut)[1] = (short)zy; }")
    PGW('Game/C/targets.c', "d2x_SetRotMatrix(&identity);\nd2x_SetTransVector(&dummy);\nsetPolyFT4(pPoly);",
        "d2x_SetRotMatrix(&identity);\n\td2x_SetTransVector(&dummy);\n\t/*d2x-zn*/ D2XCam zcam; d2x_cam(&zcam); unsigned int zsz = 0;\n\tsetPolyFT4(pPoly);")
    PGW('Game/C/targets.c', "d2x_stsz(&sz);", "sz = (int)zsz;")

    # D2-1n: DrawRotor (event.c): projecao direta
    PGW('Game/C/event.c', "d2x_ldv3(&v[0], &v[1], &v[2]);\nd2x_rtpt();\npoly = (POLY_FT4*)current->primptr;\n*(ushort*)&poly->u0 = *(ushort*)&HelicopterData.rotorTexture.coords.u0;",
        "/*d2x-rt*/ D2XCam rcam; d2x_cam(&rcam); int rx0, ry0, rx1, ry1, rx2, ry2, rx3, ry3; unsigned int rz0, rz1, rz2, rz3;\n\tD2X_PV(rcam, &v[0], rx0, ry0, rz0); D2X_PV(rcam, &v[1], rx1, ry1, rz1); D2X_PV(rcam, &v[2], rx2, ry2, rz2);\n"
        "\tpoly = (POLY_FT4*)current->primptr;\n\t*(ushort*)&poly->u0 = *(ushort*)&HelicopterData.rotorTexture.coords.u0;")
    PGW('Game/C/event.c', "d2x_avsz3();\nd2x_stsxy3(&poly->x2, &poly->x1, &poly->x0);\nd2x_stsz(&z);\nz = z + 1000 >> 3;\nd2x_ldv0(&v[3]);\nd2x_rtps();\nd2x_stsxy(&poly->x3);",
        "poly->x2 = (short)rx0; poly->y2 = (short)ry0; poly->x1 = (short)rx1; poly->y1 = (short)ry1; poly->x0 = (short)rx2; poly->y0 = (short)ry2;\n\tz = (int)rz2;\n\tz = z + 1000 >> 3;\n"
        "\tD2X_PV(rcam, &v[3], rx3, ry3, rz3);\n\tpoly->x3 = (short)rx3; poly->y3 = (short)ry3;")
    PGW('Game/C/event.c', "d2x_ldv0(&v[3]);\nd2x_rtps();\nd2x_stsxy(&poly->x1);\naddPrim(current->ot + z, poly);",
        "D2X_PV(rcam, &v[3], rx3, ry3, rz3);\n\tpoly->x1 = (short)rx3; poly->y1 = (short)ry3;\n\taddPrim(current->ot + z, poly);")

    # D2-1o: Tile1x1 e drawMesh (tile.c, chao sem luz): projecao direta, NCLIP e OTZ a partir dos valores projetados
    PGW('Game/C/tile.c', "d2x_ldv3(&srcVerts[polys->v0], &srcVerts[polys->v1], &srcVerts[polys->v3]);\nd2x_rtpt();\n// get culling value\nd2x_nclip();\nd2x_stopz(&opz);",
        "/*d2x-t1*/ int tx0, ty0, tx1, ty1, tx2, ty2, tx3, ty3; unsigned int tz0, tz1, tz2, tz3;\n\t\tD2X_PV(tcam, &srcVerts[polys->v0], tx0, ty0, tz0); D2X_PV(tcam, &srcVerts[polys->v1], tx1, ty1, tz1); D2X_PV(tcam, &srcVerts[polys->v3], tx2, ty2, tz2);\n"
        "\t\topz = d2x_nclip_xy(tx0, ty0, tx1, ty1, tx2, ty2);")
    PGW('Game/C/tile.c', "d2x_stsxy3(&prims->x0, &prims->x1, &prims->x2);\n// translate 4th vert and get OT Z value\nd2x_ldv0(&srcVerts[polys->v2]);\nd2x_rtps();\nd2x_avsz4();\nd2x_stotz(&Z);\nd2x_stsxy(&prims->x3);",
        "prims->x0 = (short)tx0; prims->y0 = (short)ty0; prims->x1 = (short)tx1; prims->y1 = (short)ty1; prims->x2 = (short)tx2; prims->y2 = (short)ty2;\n\t\t\tD2X_PV(tcam, &srcVerts[polys->v2], tx3, ty3, tz3);\n"
        "\t\t\tZ = d2x_otz4(tz0, tz1, tz2, tz3);\n\t\t\tprims->x3 = (short)tx3; prims->y3 = (short)ty3;")
    PGW('Game/C/tile.c', "i = model->num_polys;\nwhile (i-- > 0)\n{\n// iterate through polygons\n// with skipping\nptype = polys->id & 0x1f;\n// perform transform\n/*d2x-t1*/",
        "i = model->num_polys;\n\tD2XCam tcam; d2x_cam(&tcam); /*d2x-t0*/\n\twhile (i-- > 0)\n\t{\n\t\t// iterate through polygons\n\t\t// with skipping\n\t\tptype = polys->id & 0x1f;\n\n\t\t// perform transform\n\t\t/*d2x-t1*/")
    PGW('Game/C/tile.c', "d2x_ldv3(&(*VSP)[index][0], &(*VSP)[index][1], &(*VSP)[index][2]);\nd2x_rtpt();\nd2x_nclip();\nd2x_stopz(&opz);\nd2x_avsz3();\nd2x_stotz(&z);",
        "/*d2x-dm*/ D2XCam mcam; d2x_cam(&mcam); int mx0, my0, mx1, my1, mx2, my2, mx3, my3; unsigned int mz0, mz1, mz2, mz3;\n\t\tD2X_PV(mcam, &(*VSP)[index][0], mx0, my0, mz0); D2X_PV(mcam, &(*VSP)[index][1], mx1, my1, mz1); D2X_PV(mcam, &(*VSP)[index][2], mx2, my2, mz2);\n"
        "\t\topz = d2x_nclip_xy(mx0, my0, mx1, my1, mx2, my2);\n\t\tz = d2x_otz3(mz0, mz1, mz2);")
    PGW('Game/C/tile.c', "d2x_stsxy3(&prim->x0, &prim->x1, &prim->x2);\nd2x_ldv0(&(*VSP)[index][3]);\nd2x_rtps();\nd2x_stsxy(&prim->x3);\n*(ushort*)&prim->u0 = (*VSP)[index][0].uv.val;",
        "prim->x0 = (short)mx0; prim->y0 = (short)my0; prim->x1 = (short)mx1; prim->y1 = (short)my1; prim->x2 = (short)mx2; prim->y2 = (short)my2;\n\t\t\tD2X_PV(mcam, &(*VSP)[index][3], mx3, my3, mz3);\n\t\t\tprim->x3 = (short)mx3; prim->y3 = (short)my3;\n\t\t\t*(ushort*)&prim->u0 = (*VSP)[index][0].uv.val;")

    # D2-1o (cont.): variantes com luz dinamica (Tile1x1Lit, drawMeshLit): vertice no espaco da camera direto
    R('Game/C/tile.c', r'(?:gte|d2x)_ldv0\((&srcVerts\[polys->v\d\])\);\s*(?:gte|d2x)_rtps\(\);\s*(?:gte|d2x)_stsv\(&tmpPos\);',
      lambda m: 'D2X_PVL(tcam, ' + m.group(1) + ', tmpPos);')
    R('Game/C/tile.c', r'(?:gte|d2x)_ldv0\((&\(\*VSP\)\[index\]\[\d\])\);\s*(?:gte|d2x)_rtps\(\);\s*(?:gte|d2x)_stsv\(&tmpPos\);',
      lambda m: 'D2X_PVL(mcam, ' + m.group(1) + ', tmpPos);')
    PGW('Game/C/tile.c', "d2x_stsxy3(&prim->x0, &prim->x1, &prim->x2);\nd2x_ldv0(&(*VSP)[index][3]);\nd2x_rtps();\nd2x_stsxy(&prim->x3);\nd2_st_b4(&prim->r0, plotContext.colour);",
        "prim->x0 = (short)mx0; prim->y0 = (short)my0; prim->x1 = (short)mx1; prim->y1 = (short)my1; prim->x2 = (short)mx2; prim->y2 = (short)my2;\n\t\t\tD2X_PV(mcam, &(*VSP)[index][3], mx3, my3, mz3);\n\t\t\tprim->x3 = (short)mx3; prim->y3 = (short)my3;\n\t\t\td2_st_b4(&prim->r0, plotContext.colour);")

    # D2-1p: direcao da fumaca (cosmetic.c): rotacao direta pela matriz do desenho do carro
    PGW('Game/C/cosmetic.c', "d2x_ldv0(&svec);\nd2x_rtir();\nd2x_stsv(&smokedir);",
        "d2x_rt_sv(&cp->hd.drawCarMat, &svec, &smokedir); /*d2x-sm*/")

    # D2-1q: DisplayWater (debris.c, agua do Driver 1, quase sem uso): projecao direta
    PGW('Game/C/debris.c', "d2x_ldv3(&vert[0], &vert[1], &vert[2]);\nd2x_rtpt();\nsetPolyFT4(poly);\npoly->r0 = NightAmbient;",
        "/*d2x-wt*/ D2XCam wtc; d2x_cam(&wtc); int wx0, wy0, wx1, wy1, wx2, wy2, wx3, wy3; unsigned int wz0, wz1, wz2, wz3;\n\tD2X_PV(wtc, &vert[0], wx0, wy0, wz0); D2X_PV(wtc, &vert[1], wx1, wy1, wz1); D2X_PV(wtc, &vert[2], wx2, wy2, wz2);\n\tsetPolyFT4(poly);\n\tpoly->r0 = NightAmbient;")
    PGW('Game/C/debris.c', "d2x_stsxy3(&poly->x0, &poly->x1, &poly->x2);\nd2x_stsz3(&z1, &z2, &z3);\nd2x_ldv0(&vert[3]);\nd2x_rtps();\nd2x_stsxy(&poly->x3);",
        "poly->x0 = (short)wx0; poly->y0 = (short)wy0; poly->x1 = (short)wx1; poly->y1 = (short)wy1; poly->x2 = (short)wx2; poly->y2 = (short)wy2;\n\tz1 = (int)wz0; z2 = (int)wz1; z3 = (int)wz2;\n\tD2X_PV(wtc, &vert[3], wx3, wy3, wz3);\n\tpoly->x3 = (short)wx3; poly->y3 = (short)wy3;")
    PGW('Game/C/debris.c', "d2x_stsz(&z4);\nz = z1 + z2 + z3 + z4 >> 5;", "z4 = (int)wz3;\n\n\tz = z1 + z2 + z3 + z4 >> 5;")

    # D2-1r: iluminacao de carros (cars.c): luz no espaco do carro e NCCS/NCCT direto das matrizes (d2x_light_nat), sem registradores
    PGW('Game/C/cars.c', "d2x_ldv0(&lightsourcevector);\nd2x_rtv0();\nd2x_stsv(light_matrix.m[0]);",
        "d2x_rt_sv(&scratchPadMat, &lightsourcevector, (SVECTOR*)light_matrix.m[0]); /*d2x-cl*/")
    PGW('Game/C/cars.c', "setupLightingMatrices();\nGT3rgb = combointensity & 0xffffffU | 0x34000000;\nd2x_setrgbc(GT3rgb);",
        "GT3rgb = combointensity & 0xffffffU | 0x34000000;\n\t\tconst int lbk = (gTimeOfDay == TIME_NIGHT ? 48 : 140) << 4; /*d2x-cl2*/")
    # build limpo: o lote 13 (d2x-ns) ja tirou o SetTransVector antes de a camera da carroceria (d2x-c8) casar; mesma camera na forma pos-ns
    P('Game/C/cars.c', "\t/*d2x-ns*/ d2x_rtv_pos(matrix, pos, &cog, &modelLocation);\n\n\tplotNewCarModel(car, palette);\n}",
      "\t/*d2x-ns*/ d2x_rtv_pos(matrix, pos, &cog, &modelLocation);\n\tD2XCam ccam; d2x_cam_rt(&ccam, matrix, (const int *)&modelLocation); d2_drawcam = &ccam; /*d2x-c8*/\n\n\tplotNewCarModel(car, palette);\n\td2_drawcam = 0;\n}")
    # build limpo: o R 'norgbc' (acima) ja trocou o setrgbc por comentario antes do PGW anterior casar; mesma troca na forma pos-norgbc
    R('Game/C/cars.c', r'setupLightingMatrices\(\);\s*GT3rgb = combointensity & 0xffffffU \| 0x34000000;\s*/\*d2x-norgbc\*/',
      lambda m: "GT3rgb = combointensity & 0xffffffU | 0x34000000;\n\t\tconst int lbk = (gTimeOfDay == TIME_NIGHT ? 48 : 140) << 4; /*d2x-cl2*/")
    PGW('Game/C/cars.c', "d2x_ldv3(&norms[0], &norms[1], &norms[2]);\nd2x_ncct();\nd2x_strgb3(&c0, &c1, &c2);",
        "d2x_light_nat(&light_matrix, &colour_matrix, lbk, lbk, lbk, GT3rgb, &norms[0], (unsigned char*)&c0);\n\t\t\td2x_light_nat(&light_matrix, &colour_matrix, lbk, lbk, lbk, GT3rgb, &norms[1], (unsigned char*)&c1);\n\t\t\td2x_light_nat(&light_matrix, &colour_matrix, lbk, lbk, lbk, GT3rgb, &norms[2], (unsigned char*)&c2);")
    PGW('Game/C/cars.c', "}\nrestoreLightingMatrices();\n}\n}\n// [D] [T]\nvoid DrawWheelObject",
        "}\n\t}\n}\n\n// [D] [T]\nvoid DrawWheelObject")
    PGW('Game/C/cars.c', "setupLightingMatrices();\nd2x_ldv0(&v);\nd2x_setrgbc(lightlevel);\nd2x_nccs();",
        "{ const int bkv = (gTimeOfDay == TIME_NIGHT ? 48 : 140) << 4; d2x_light_nat(&light_matrix, &colour_matrix, bkv, bkv, bkv, lightlevel, &v, (unsigned char*)&underIntensity); } /*d2x-ul*/")
    PGW('Game/C/cars.c', "d2x_strgb(&underIntensity);\n// draw wheel arcs", "// draw wheel arcs")
    PGW('Game/C/cars.c', "current->primptr = (char*)_pg.primptr;\nrestoreLightingMatrices();\n}", "current->primptr = (char*)_pg.primptr;\n}")

# Arquivos do GTE que foram substituidos por inteiro (port/compat/d2_xf.h): os patches antigos sobre eles deixam de valer.
GONE = {
    'PsyCross/include/psx/inline_c.h', 'PsyCross/include/psx/gtemac.h', 'PsyCross/include/psx/gtereg.h',
    'PsyCross/src/gte/PsyX_GTE.cpp', 'PsyCross/src/gte/PsyX_GTE.h', 'PsyCross/src/psx/INLINE_C.C',
}
# gte_algo -> d2x_algo (os contadores gte_peds_* do perfil ficam fora)
RENAME_RX = re.compile(r'\bgte_(?!peds_)([A-Za-z0-9_]+)')
RENAME_FILES = [
    'Game/C/debris.c', 'Game/C/cars.c', 'Game/C/tile.c', 'Game/C/motion_c.c', 'Game/C/draw.c', 'Game/C/shadow.c',
    'Game/C/event.c', 'Game/C/job_fx.c', 'Game/C/sky.c', 'Game/C/targets.c', 'Game/C/cosmetic.c', 'Game/C/sound.c',
    'Game/C/overmap.c', 'Game/C/drivinggames.c', 'Game/C/bomberman.c', 'Game/ASM/rndrasm.c',
    'PsyCross/src/psx/LIBGTE.C',
]
def rename(t): return RENAME_RX.sub(lambda m: 'd2x_' + m.group(1), t)
