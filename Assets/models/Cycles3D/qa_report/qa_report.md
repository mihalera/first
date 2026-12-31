# MiBoX 3D Hardware Automated QA Report

| Device | Status | Meshes | Critical | Warning | Info | Time (s) |
| :--- | :---: | ---: | ---: | ---: | ---: | ---: |
| `valves` | PASS | 510 | 0 | 0 | 3 | 19.1 |
| `tape` | PASS | 266 | 0 | 1 | 21 | 11.6 |
| `vinyl` | PASS | 154 | 0 | 0 | 0 | 3.3 |
| `preamp` | PASS | 147 | 0 | 0 | 2 | 2.8 |
| `dibox` | PASS | 82 | 0 | 0 | 4 | 1.2 |
| `xfmr` | PASS | 270 | 0 | 2 | 18 | 9.4 |
| `transistor` | PASS | 168 | 0 | 4 | 5 | 4.9 |
| `ampcab` | PASS | 252 | 0 | 2 | 5 | 8.1 |

## `valves` (PASS)
### INFO (3)
1. **`[internal_interpenetration]`** Hidden internal overlap (2.40 mm) between OctalBore_L and TubeBase_L
2. **`[internal_interpenetration]`** Hidden internal overlap (2.40 mm) between OctalBore_R and TubeBase_R
3. **`[internal_interpenetration]`** Hidden internal overlap (2.40 mm) between OctalBore_M and TubeBase_M

## `tape` (PASS)
- Hero overlay: `D:\Desktop\FiLIKs\VST\first\Assets\models\Cycles3D\qa_report\tape_debug_hero.png`
### WARNING (1)
1. **`[dial_tick_occluded]`** Dial tick on FrontFaceplate (tape_front_dark.png) UV=[0.44..0.45,0.16..0.20] is 22% hidden behind KnobBody_0(2/9) in hero view
### INFO (21)
1. **`[internal_interpenetration]`** Hidden internal overlap (6.00 mm) between PlinthBase and SideCheek_-1
2. **`[internal_interpenetration]`** Hidden internal overlap (6.00 mm) between PlinthBase and SideCheek_1
3. **`[internal_interpenetration]`** Hidden internal overlap (2.00 mm) between WaistGroove and ChassisWedge
4. **`[internal_interpenetration]`** Hidden internal overlap (8.00 mm) between WaistGroove and SideCheek_-1
5. **`[internal_interpenetration]`** Hidden internal overlap (8.00 mm) between WaistGroove and SideCheek_1
6. **`[internal_interpenetration]`** Hidden internal overlap (2.00 mm) between SideCheek_-1 and FrontApronBody
7. **`[internal_interpenetration]`** Hidden internal overlap (2.00 mm) between SideCheek_1 and FrontApronBody
8. **`[internal_interpenetration]`** Hidden internal overlap (2.00 mm) between MotorWellLip_L and HubSpindle_L
9. **`[internal_interpenetration]`** Hidden internal overlap (3.39 mm) between BrakeDrum_L and ReelL_studer_BackFlange
10. **`[internal_interpenetration]`** Hidden internal overlap (2.00 mm) between MotorWellLip_R and HubSpindle_R
11. **`[internal_interpenetration]`** Hidden internal overlap (3.39 mm) between BrakeDrum_R and ReelR_studer_BackFlange
12. **`[internal_interpenetration]`** Hidden internal overlap (5.00 mm) between HeadBase and HeadBracket_0
13. **`[internal_interpenetration]`** Hidden internal overlap (3.20 mm) between HeadBase and HeadPole_0
14. **`[internal_interpenetration]`** Hidden internal overlap (2.20 mm) between HeadBase and HeadCrown_0
15. **`[internal_interpenetration]`** Hidden internal overlap (5.00 mm) between HeadBase and HeadBracket_1
16. **`[internal_interpenetration]`** Hidden internal overlap (3.20 mm) between HeadBase and HeadPole_1
17. **`[internal_interpenetration]`** Hidden internal overlap (2.20 mm) between HeadBase and HeadCrown_1
18. **`[internal_interpenetration]`** Hidden internal overlap (5.00 mm) between HeadBase and HeadBracket_2
19. **`[internal_interpenetration]`** Hidden internal overlap (3.20 mm) between HeadBase and HeadPole_2
20. **`[internal_interpenetration]`** Hidden internal overlap (2.20 mm) between HeadBase and HeadCrown_2
21. **`[mesh_zero_area_faces]`** TapeRemote_Nut has 12 degenerate zero-area faces (<1e-12 m^2)

## `vinyl` (PASS)
- No issues detected.

## `preamp` (PASS)
### INFO (2)
1. **`[internal_interpenetration]`** Hidden internal overlap (2.05 mm) between PreCore and PreRearInBezel
2. **`[mesh_zero_area_faces]`** PreRearTRS_Nut has 8 degenerate zero-area faces (<1e-12 m^2)

## `dibox` (PASS)
### INFO (4)
1. **`[internal_interpenetration]`** Hidden internal overlap (4.20 mm) between DICore and DIBumper_-1
2. **`[internal_interpenetration]`** Hidden internal overlap (4.20 mm) between DICore and DIBumper_1
3. **`[internal_interpenetration]`** Hidden internal overlap (3.00 mm) between DICore and DIFrontRecess
4. **`[mesh_zero_area_faces]`** DILinkOut_Nut has 8 degenerate zero-area faces (<1e-12 m^2)

## `xfmr` (PASS)
- Hero overlay: `D:\Desktop\FiLIKs\VST\first\Assets\models\Cycles3D\qa_report\xfmr_debug_hero.png`
### WARNING (2)
1. **`[dial_tick_occluded]`** Dial tick on XfFace (xfmr_face_dark.png) UV=[0.33..0.34,0.52..0.56] is 100% hidden behind XfKnob_-0.03(8/8) in hero view
2. **`[dial_tick_occluded]`** Dial tick on XfFace (xfmr_face_dark.png) UV=[0.56..0.57,0.52..0.56] is 33% hidden behind XfKnob_0.03(3/9) in hero view
### INFO (18)
1. **`[internal_interpenetration]`** Hidden internal overlap (2.80 mm) between XfBody and XfCheek_-1
2. **`[internal_interpenetration]`** Hidden internal overlap (2.80 mm) between XfBody and XfCheek_1
3. **`[internal_interpenetration]`** Hidden internal overlap (2.50 mm) between XfL_Base and XfL_TieRod_-1_-1
4. **`[internal_interpenetration]`** Hidden internal overlap (2.50 mm) between XfL_Base and XfL_TieRod_-1_1
5. **`[internal_interpenetration]`** Hidden internal overlap (2.50 mm) between XfL_Base and XfL_TieRod_1_-1
6. **`[internal_interpenetration]`** Hidden internal overlap (2.50 mm) between XfL_Base and XfL_TieRod_1_1
7. **`[internal_interpenetration]`** Hidden internal overlap (4.50 mm) between XfL_TopClamp and XfL_TieRod_-1_-1
8. **`[internal_interpenetration]`** Hidden internal overlap (4.50 mm) between XfL_TopClamp and XfL_TieRod_-1_1
9. **`[internal_interpenetration]`** Hidden internal overlap (4.50 mm) between XfL_TopClamp and XfL_TieRod_1_-1
10. **`[internal_interpenetration]`** Hidden internal overlap (4.50 mm) between XfL_TopClamp and XfL_TieRod_1_1
11. **`[internal_interpenetration]`** Hidden internal overlap (2.50 mm) between XfR_Base and XfR_TieRod_-1_-1
12. **`[internal_interpenetration]`** Hidden internal overlap (2.50 mm) between XfR_Base and XfR_TieRod_-1_1
13. **`[internal_interpenetration]`** Hidden internal overlap (2.50 mm) between XfR_Base and XfR_TieRod_1_-1
14. **`[internal_interpenetration]`** Hidden internal overlap (2.50 mm) between XfR_Base and XfR_TieRod_1_1
15. **`[internal_interpenetration]`** Hidden internal overlap (4.50 mm) between XfR_TopClamp and XfR_TieRod_-1_-1
16. **`[internal_interpenetration]`** Hidden internal overlap (4.50 mm) between XfR_TopClamp and XfR_TieRod_-1_1
17. **`[internal_interpenetration]`** Hidden internal overlap (4.50 mm) between XfR_TopClamp and XfR_TieRod_1_-1
18. **`[internal_interpenetration]`** Hidden internal overlap (4.50 mm) between XfR_TopClamp and XfR_TieRod_1_1

## `transistor` (PASS)
- Hero overlay: `D:\Desktop\FiLIKs\VST\first\Assets\models\Cycles3D\qa_report\transistor_debug_hero.png`
### WARNING (4)
1. **`[dial_tick_occluded]`** Dial tick on FrontDeckPCBTop (transistor_pcb.png) UV=[0.16..0.16,0.92..0.95] is 100% hidden behind TO5Clip_0(14/14) in hero view
2. **`[dial_tick_occluded]`** Dial tick on FrontDeckPCBTop (transistor_pcb.png) UV=[0.84..0.84,0.92..0.95] is 100% hidden behind CapBody_1(14/14) in hero view
3. **`[dial_tick_occluded]`** Dial tick on TrFace (transistor_face_dark.png) UV=[0.44..0.45,0.47..0.50] is 40% hidden behind TrKnob_0.00(4/10) in hero view
4. **`[dial_tick_occluded]`** Dial tick on TrFace (transistor_face_dark.png) UV=[0.21..0.22,0.48..0.50] is 100% hidden behind TrKnob_-0.07(7/8), TrKnobCap_-0.07(1/8) in hero view
### INFO (5)
1. **`[internal_interpenetration]`** Hidden internal overlap (2.30 mm) between TrSinkBase and FrontDeckRail
2. **`[mesh_zero_area_faces]`** TrInL_Nut has 8 degenerate zero-area faces (<1e-12 m^2)
3. **`[mesh_zero_area_faces]`** TrInR_Nut has 8 degenerate zero-area faces (<1e-12 m^2)
4. **`[mesh_zero_area_faces]`** TrOutL_Nut has 8 degenerate zero-area faces (<1e-12 m^2)
5. **`[mesh_zero_area_faces]`** TrOutR_Nut has 8 degenerate zero-area faces (<1e-12 m^2)

## `ampcab` (PASS)
- Hero overlay: `D:\Desktop\FiLIKs\VST\first\Assets\models\Cycles3D\qa_report\ampcab_debug_hero.png`
- Rear overlay: `D:\Desktop\FiLIKs\VST\first\Assets\models\Cycles3D\qa_report\ampcab_debug_rear.png`
### WARNING (2)
1. **`[dial_tick_occluded]`** Dial tick on HeadFace (ampcab_face.png) UV=[0.22..0.23,0.56..0.59] is 12% hidden behind AmpKnob_0(1/8) in hero view
2. **`[visible_interpenetration]`** Visible model-in-model clipping: HeadShell intersects HeadSpk_-0.056_Barrel by 0.71 mm (visible in rear)
### INFO (5)
1. **`[mesh_zero_area_faces]`** CabJack_-0.015_Nut has 12 degenerate zero-area faces (<1e-12 m^2)
2. **`[mesh_zero_area_faces]`** CabJack_0.015_Nut has 12 degenerate zero-area faces (<1e-12 m^2)
3. **`[mesh_zero_area_faces]`** HeadIn_Nut has 12 degenerate zero-area faces (<1e-12 m^2)
4. **`[mesh_zero_area_faces]`** HeadSpk_-0.088_Nut has 6 degenerate zero-area faces (<1e-12 m^2)
5. **`[mesh_zero_area_faces]`** HeadSpk_-0.056_Nut has 6 degenerate zero-area faces (<1e-12 m^2)
