#include "Sound/SoundCatalog.h"

#include "Audio/ISoundCatalog.h"
#include "Audio/SoundDefinition.h"
#include "Maps/MapId.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace Client::Sound
{
namespace
{

// 0x41eac0: 0x61ccb0 starts two records, calls 0x61b350 at 7/10 and does thirteen more.
constexpr std::size_t StartupSoundCount = 150;
using CatalogRecords = std::array<Audio::SoundDefinition, 557>;

// The PE's 557 records, in order: startup, map branches, NPCs and monsters.
constexpr CatalogRecords NativeCatalog{{
    {140, "sound/iDuelWindow.wav", 1, false},
    {141, "sound/iDuelStart.wav", 1, false},
    {0, "sound/aWind.wav", 1, false},
    {1, "sound/aRain.wav", 1, false},
    {3, "sound/aDungeon.wav", 1, false},
    {2, "sound/aForest.wav", 1, false},
    {5, "sound/aTower.wav", 1, false},
    {6, "sound/aWater.wav", 1, false},
    {7, "sound/desert.wav", 1, false},
    {8, "sound/pWalk(Soil).wav", 2, false},
    {9, "sound/pWalk(Grass).wav", 2, false},
    {10, "sound/pWalk(Snow).wav", 2, false},
    {11, "sound/pSwim.wav", 2, false},
    {12, "sound/aBird1.wav", 1, true},
    {13, "sound/aBird2.wav", 1, true},
    {14, "sound/aBat.wav", 1, true},
    {15, "sound/aMouse.wav", 1, true},
    {16, "sound/aGrate.wav", 1, true},
    {17, "sound/aDoor.wav", 1, false},
    {18, "sound/aCastleDoor.wav", 1, false},
    {20, "sound/aHeaven.wav", 1, false},
    {21, "sound/aThunder01.wav", 1, false},
    {22, "sound/aThunder02.wav", 1, false},
    {23, "sound/aThunder03.wav", 1, false},
    {60, "sound/eSwingWeapon1.wav", 2, false},
    {61, "sound/eSwingWeapon2.wav", 2, false},
    {62, "sound/eSwingLightSword.wav", 2, false},
    {85, "sound/eBow.wav", 2, false},
    {86, "sound/eCrossbow.wav", 2, false},
    {87, "sound/eMix.wav", 2, false},
    {32, "sound/pDrink.wav", 1, false},
    {33, "sound/pEatApple.wav", 1, false},
    {34, "sound/pHeartBeat.wav", 1, false},
    {35, "sound/pEnergy.wav", 1, false},
    {105, "sound/pMaleScream1.wav", 2, false},
    {106, "sound/pMaleScream2.wav", 2, false},
    {107, "sound/pMaleScream3.wav", 2, false},
    {108, "sound/pMaleDie.wav", 2, false},
    {109, "sound/pFemaleScream1.wav", 2, false},
    {110, "sound/pFemaleScream2.wav", 2, false},
    {30, "sound/pDropItem.wav", 1, false},
    {31, "sound/pDropMoney.wav", 1, false},
    {69, "sound/eGem.wav", 1, false},
    {29, "sound/pGetItem.wav", 1, false},
    {111, "sound/sKnightDefense.wav", 1, false},
    {112, "sound/sKnightSkill1.wav", 1, false},
    {113, "sound/sKnightSkill2.wav", 1, false},
    {114, "sound/sKnightSkill3.wav", 1, false},
    {115, "sound/sKnightSkill4.wav", 1, false},
    {326, "sound/mShadowAttack1.wav", 1, false},
    {116, "sound/sTornado.wav", 2, true},
    {117, "sound/sEvil.wav", 2, true},
    {118, "sound/sMagic.wav", 2, true},
    {119, "sound/sHellFire.wav", 2, true},
    {120, "sound/sIce.wav", 2, true},
    {121, "sound/sFlame.wav", 2, true},
    {122, "sound/sAquaFlash.wav", 2, true},
    {68, "sound/eBreak.wav", 1, true},
    {64, "sound/eExplosion.wav", 1, true},
    {66, "sound/eMeteorite.wav", 2, true},
    {80, "sound/eThunder.wav", 1, true},
    {123, "sound/mBone1.wav", 2, true},
    {124, "sound/mBone2.wav", 2, true},
    {19, "sound/mAssassin1.wav", 1, true},
    {70, "sound/eMeleeHit1.wav", 2, false},
    {71, "sound/eMeleeHit2.wav", 2, false},
    {72, "sound/eMeleeHit3.wav", 2, false},
    {73, "sound/eMeleeHit4.wav", 2, false},
    {74, "sound/eMeleeHit5.wav", 2, false},
    {75, "sound/eMissileHit1.wav", 2, false},
    {76, "sound/eMissileHit2.wav", 2, false},
    {77, "sound/eMissileHit3.wav", 2, false},
    {78, "sound/eMissileHit4.wav", 2, false},
    {88, "sound/eFirecracker1.wav", 1, true},
    {89, "sound/eFirecracker2.wav", 1, true},
    {90, "sound/eMedal.wav", 1, true},
    {103, "sound/ePhoenixExp.wav", 1, true},
    {125, "sound/eRidingSpear.wav", 1, false},
    {126, "sound/eRaidShoot.wav", 1, false},
    {127, "sound/eSwellLife.wav", 1, false},
    {129, "sound/ePiercing.wav", 1, false},
    {130, "sound/eIceArrow.wav", 1, false},
    {131, "sound/eTelekinesis.wav", 1, false},
    {132, "sound/eSoulBarrier.wav", 1, false},
    {133, "sound/eBloodAttack.wav", 1, false},
    {134, "sound/eHitGate.wav", 1, false},
    {135, "sound/eHitGate2.wav", 1, false},
    {136, "sound/eHitCristal.wav", 1, false},
    {137, "sound/eDownGate.wav", 1, false},
    {138, "sound/eCrow.wav", 1, false},
    {142, "sound/eBlastPoison_1.wav", 2, false},
    {143, "sound/eBlastPoison_2.wav", 2, false},
    {144, "sound/eSuddenIce_1.wav", 2, false},
    {145, "sound/eSuddenIce_2.wav", 2, false},
    {146, "sound/eHellFire2_1.wav", 1, false},
    {147, "sound/eHellFire2_2.wav", 1, false},
    {148, "sound/eCombo.wav", 1, false},
    {149, "sound/eRageBlow_1.wav", 1, false},
    {150, "sound/eRageBlow_2.wav", 1, false},
    {151, "sound/eRageBlow_3.wav", 1, false},
    {152, "sound/pLevelUp.wav", 1, false},
    {102, "sound/nMalonSkillMaster.wav", 1, false},
    {158, "sound/aChaos.wav", 1, false},
    {159, "sound/aChaosEnd.wav", 1, false},
    {96, "sound/pMaleScream.wav", 1, false},
    {97, "sound/eWallFall.wav", 1, false},
    {94, "sound/eMonsterBoom1.wav", 2, false},
    {95, "sound/eMonsterBoom2.wav", 2, false},
    {156, "sound/eElec1.wav", 1, false},
    {157, "sound/eElec2.wav", 1, false},
    {451, "sound/pHorseStep1.wav", 1, false},
    {452, "sound/pHorseStep2.wav", 1, false},
    {453, "sound/pHorseStep3.wav", 1, false},
    {454, "sound/pDarkPain.wav", 1, false},
    {455, "sound/pDarkDeath.wav", 1, false},
    {456, "sound/sDarkSpear.wav", 1, false},
    {457, "sound/eFirebust.wav", 1, false},
    {458, "sound/eFirebustBoom.wav", 1, false},
    {459, "sound/eSummon.wav", 1, false},
    {461, "sound/sDarkElecSpike.wav", 1, false},
    {460, "sound/sDarkElecSpikeReady.wav", 1, false},
    {462, "sound/sDarkEarthQuake.wav", 1, false},
    {463, "sound/sDarkCritical.wav", 1, false},
    {464, "sound/DSpirit_Missile.wav", 4, false},
    {465, "sound/DSpirit_Shout.wav", 1, false},
    {466, "sound/DSpirit_Rush.wav", 3, false},
    {627, "sound/pW_run-01.wav", 1, false},
    {628, "sound/pW_run-02.wav", 1, false},
    {629, "sound/pW_run-03.wav", 1, false},
    {630, "sound/pW_step-01.wav", 1, false},
    {631, "sound/pW_step-02.wav", 1, false},
    {632, "sound/pWdeath.wav", 1, false},
    {633, "sound/pWidle1.wav", 1, false},
    {634, "sound/pWidle2.wav", 1, false},
    {635, "sound/pWpain1.wav", 1, false},
    {635, "sound/pWpain2.wav", 1, false},
    {637, "sound/pWskill.wav", 1, false},
    {4, "sound/iTitle.wav", 1, false},
    {27, "sound/iButtonMove.wav", 2, false},
    {25, "sound/iButtonClick.wav", 1, false},
    {26, "sound/iButtonError.wav", 1, false},
    {28, "sound/iCreateWindow.wav", 1, false},
    {37, "sound/iRepair.wav", 1, false},
    {38, "sound/iWhisper.wav", 1, false},
    {40, "sound/iFMSGAlert.wav", 1, false},
    {41, "sound/iFMailAlert.wav", 1, false},
    {42, "sound/iFLogInAlert.wav", 1, false},
    {91, "sound/iEvent3min.wav", 1, false},
    {92, "sound/iEventStart.wav", 1, false},
    {93, "sound/iEventEnd.wav", 1, false},
    {139, "sound/iBloodCastle.wav", 1, false},
    {153, "sound/iChaosCastle.wav", 1, false},
    {467, "sound/aKalima.wav", 1, false},
    {468, "sound/aKalima01.wav", 1, false},
    {469, "sound/aKalima02.wav", 1, false},
    {470, "sound/aKalimaWaterFall.wav", 3, false},
    {471, "sound/aKalimaStone.wav", 3, false},
    {472, "sound/mDeathBubble.wav", 1, false},
    {473, "sound/mKundunAmbient1.wav", 1, false},
    {474, "sound/mKundunAmbient2.wav", 1, false},
    {475, "sound/mKundunRoar.wav", 1, false},
    {476, "sound/mKundunSight.wav", 1, false},
    {477, "sound/mKundunShudder.wav", 1, false},
    {478, "sound/mKundunDestory.wav", 1, false},
    {479, "sound/eSkull.wav", 1, false},
    {480, "sound/eGreatPoison.wav", 1, false},
    {481, "sound/eGreatShield.wav", 1, false},
    {482, "sound/battlecastle/aSiegeAmbi.wav", 1, true},
    {483, "sound/battlecastle/RanAmbi1.wav", 1, true},
    {484, "sound/battlecastle/RanAmbi2.wav", 1, true},
    {485, "sound/battlecastle/RanAmbi3.wav", 1, true},
    {486, "sound/battlecastle/RanAmbi4.wav", 1, true},
    {487, "sound/battlecastle/RanAmbi5.wav", 1, true},
    {488, "sound/battlecastle/oGuardStoneDis.wav", 1, true},
    {489, "sound/battlecastle/oProtectionDis.wav", 1, true},
    {490, "sound/battlecastle/oSWFire.wav", 1, true},
    {491, "sound/battlecastle/oSWHitG.wav", 4, true},
    {492, "sound/battlecastle/oSWHit.wav", 4, true},
    {493, "sound/battlecastle/oCDoorMove.wav", 1, true},
    {494, "sound/battlecastle/mGMercAttack.wav", 1, true},
    {614, "sound/battlecastle/sDStun.wav", 4, true},
    {615, "sound/battlecastle/sDStunCancel.wav", 4, true},
    {616, "sound/battlecastle/sDSwllMana.wav", 4, true},
    {617, "sound/battlecastle/sDTrans.wav", 4, true},
    {618, "sound/battlecastle/sDStunCancel.wav", 4, true},
    {619, "sound/battlecastle/sDMagicCancel.wav", 4, true},
    {620, "sound/battlecastle/sCHaveyBlow.wav", 4, true},
    {621, "sound/battlecastle/sCShockWave.wav", 4, true},
    {622, "sound/battlecastle/sCFireArrow.wav", 4, true},
    {623, "sound/battlecastle/sCMW.wav", 4, true},
    {624, "sound/battlecastle/sCColdAttack.wav", 4, true},
    {625, "sound/battlecastle/sCDarkAttack.wav", 4, true},
    {626, "sound/battlecastle/sCDarkAssist.wav", 1, true},
    {495, "sound/w31/aW31.wav", 1, true},
    {496, "sound/w31/mAWidle1.wav", 1, false},
    {497, "sound/w31/mAWidle2.wav", 1, false},
    {498, "sound/w31/mAWattack1.wav", 1, false},
    {499, "sound/w31/mAWattack2.wav", 1, false},
    {500, "sound/w31/mAWdeath.wav", 1, false},
    {501, "sound/w31/mLWidle1.wav", 1, false},
    {502, "sound/w31/mLWidle2.wav", 1, false},
    {503, "sound/w31/mLWattack1.wav", 1, false},
    {504, "sound/w31/mLWattack2.wav", 1, false},
    {505, "sound/w31/mLWdeath.wav", 1, false},
    {506, "sound/w31/mPGidle1.wav", 1, false},
    {507, "sound/w31/mPGidle2.wav", 1, false},
    {508, "sound/w31/mPGattack1.wav", 1, false},
    {509, "sound/w31/mPGattack2.wav", 1, false},
    {510, "sound/w31/mPGeff1.wav", 1, false},
    {511, "sound/w31/mPGdeath.wav", 1, false},
    {512, "sound/w31/mQBidle1.wav", 1, false},
    {513, "sound/w31/mQBidle2.wav", 1, false},
    {514, "sound/w31/mQBattack1.wav", 1, false},
    {515, "sound/w31/mQBattack2.wav", 1, false},
    {516, "sound/w31/mQBdeath.wav", 1, false},
    {517, "sound/w31/mFGidle1.wav", 1, false},
    {518, "sound/w31/mFGidle2.wav", 1, false},
    {519, "sound/w31/mFGattack1.wav", 1, false},
    {520, "sound/w31/mFGattack2.wav", 1, false},
    {521, "sound/w31/mFGdeath.wav", 1, false},
    {522, "sound/w31/mELOidle1.wav", 1, false},
    {523, "sound/w31/mELOattack1.wav", 1, false},
    {524, "sound/w31/mELOattack2.wav", 1, false},
    {525, "sound/w31/mELOeff1.wav", 1, false},
    {526, "sound/w31/mELOdeath.wav", 1, false},
    {582, "sound/w34/aida_ambi.wav", 1, true},
    {583, "sound/w34/bg_idle1.wav", 1, false},
    {584, "sound/w34/bg_idle2.wav", 1, false},
    {585, "sound/w34/bg_attack1.wav", 1, false},
    {586, "sound/w34/bg_attack2.wav", 1, false},
    {587, "sound/w34/bg_death.wav", 1, false},
    {588, "sound/w34/dr_idle1.wav", 1, false},
    {589, "sound/w34/dr_idle2.wav", 1, false},
    {590, "sound/w34/dr_attack1.wav", 1, false},
    {591, "sound/w34/dr_attack2.wav", 1, false},
    {592, "sound/w34/dr_death.wav", 1, false},
    {593, "sound/w34/dt_idle1.wav", 1, false},
    {594, "sound/w34/dt_idle2.wav", 1, false},
    {595, "sound/w34/dt_attack1.wav", 1, false},
    {596, "sound/w34/dt_attack2.wav", 1, false},
    {597, "sound/w34/dt_death.wav", 1, false},
    {598, "sound/w34/fo_idle1.wav", 1, false},
    {599, "sound/w34/fo_idle2.wav", 1, false},
    {600, "sound/w34/fo_attack1.wav", 1, false},
    {601, "sound/w34/fo_attack2.wav", 1, false},
    {602, "sound/w34/fo_death.wav", 1, false},
    {603, "sound/w34/hm_idle1.wav", 1, false},
    {604, "sound/w34/hm_idle2.wav", 1, false},
    {605, "sound/w34/hm_attack1.wav", 1, false},
    {606, "sound/w34/hm_firelay.wav", 1, false},
    {607, "sound/w34/hm_bloodywind.wav", 1, false},
    {608, "sound/w34/hm_death.wav", 1, false},
    {609, "sound/w34/wq_idle1.wav", 1, false},
    {610, "sound/w34/wq_idle2.wav", 1, false},
    {611, "sound/w34/wq_attack1.wav", 1, false},
    {612, "sound/w34/wq_attack2.wav", 1, false},
    {613, "sound/w34/wq_death.wav", 1, false},
    {156, "sound/eElec1.wav", 1, false},
    {157, "sound/eElec2.wav", 1, false},
    {527, "sound/w35/crywolf_ambi.wav", 1, true},
    {528, "sound/w35/ww_idle1.wav", 1, false},
    {529, "sound/w35/ww_idle2.wav", 1, false},
    {530, "sound/w35/ww_attack1.wav", 1, false},
    {531, "sound/w35/ww_attack2.wav", 1, false},
    {532, "sound/w35/ww_death.wav", 1, false},
    {533, "sound/w35/ww_s1_idle1.wav", 1, false},
    {534, "sound/w35/ww_s1_idle2.wav", 1, false},
    {535, "sound/w35/ww_s1_attack1.wav", 1, false},
    {536, "sound/w35/ww_s1_attack2.wav", 1, false},
    {537, "sound/w35/ww_s1_death.wav", 1, false},
    {538, "sound/w35/ww_s2_idle1.wav", 1, false},
    {539, "sound/w35/ww_s2_idle2.wav", 1, false},
    {540, "sound/w35/ww_s2_attack1.wav", 1, false},
    {541, "sound/w35/ww_s2_attack2.wav", 1, false},
    {542, "sound/w35/ww_s2_death.wav", 1, false},
    {543, "sound/w35/ww_s3_idle1.wav", 1, false},
    {544, "sound/w35/ww_s3_idle2.wav", 1, false},
    {545, "sound/w35/ww_s3_attack1.wav", 1, false},
    {546, "sound/w35/ww_s3_attack2.wav", 1, false},
    {547, "sound/w35/ww_s3_death.wav", 1, false},
    {548, "sound/w35/soram_idle1.wav", 1, false},
    {549, "sound/w35/soram_idle2.wav", 1, false},
    {550, "sound/w35/soram_attack1.wav", 1, false},
    {551, "sound/w35/soram_attack2.wav", 1, false},
    {552, "sound/w35/soram_death.wav", 1, false},
    {553, "sound/w35/balram_idle1.wav", 1, false},
    {554, "sound/w35/balram_idle2.wav", 1, false},
    {555, "sound/w35/balram_attack1.wav", 1, false},
    {556, "sound/w35/balram_attack2.wav", 1, false},
    {557, "sound/w35/balram_death.wav", 1, false},
    {558, "sound/w35/balga_idle1.wav", 1, false},
    {559, "sound/w35/balga_idle2.wav", 1, false},
    {560, "sound/w35/balga_at1.wav", 1, false},
    {561, "sound/w35/balga_at2.wav", 1, false},
    {562, "sound/w35/balga_death.wav", 1, false},
    {563, "sound/w35/balga_skill1.wav", 1, false},
    {564, "sound/w35/balga_skill2.wav", 1, false},
    {565, "sound/w35/darkelf_idle1.wav", 1, false},
    {566, "sound/w35/darkelf_idle2.wav", 1, false},
    {567, "sound/w35/darkelf_at1.wav", 1, false},
    {568, "sound/w35/darkelf_at2.wav", 1, false},
    {569, "sound/w35/darkelf_death.wav", 1, false},
    {570, "sound/w35/darkelf_skill1.wav", 1, false},
    {571, "sound/w35/darkelf_skill2.wav", 1, false},
    {572, "sound/w35/dths_idle1.wav", 1, false},
    {573, "sound/w35/dths_idle2.wav", 1, false},
    {574, "sound/w35/dths_at1.wav", 1, false},
    {575, "sound/w35/dths_at2.wav", 1, false},
    {576, "sound/w35/dths_deat.wav", 1, false},
    {577, "sound/w35/tanker_attack.wav", 1, false},
    {578, "sound/w35/tanker_death.wav", 1, false},
    {579, "sound/w35/spawn_single.wav", 1, false},
    {580, "sound/w35/CW_win.wav", 1, false},
    {581, "sound/w35/CW_lose.wav", 1, false},
    {160, "sound/nBlackSmith.wav", 1, false},
    {160, "sound/nHarp.wav", 1, false},
    {161, "sound/nMix.wav", 1, false},
    {210, "sound/mBull1.wav", 2, true},
    {211, "sound/mBull2.wav", 2, true},
    {212, "sound/mBullAttack1.wav", 2, true},
    {213, "sound/mBullAttack2.wav", 2, true},
    {214, "sound/mBullDie.wav", 2, true},
    {215, "sound/mHound1.wav", 2, true},
    {216, "sound/mHound2.wav", 2, true},
    {217, "sound/mHoundAttack1.wav", 2, true},
    {218, "sound/mHoundAttack2.wav", 2, true},
    {219, "sound/mHoundDie.wav", 2, true},
    {220, "sound/mBudge1.wav", 2, true},
    {221, "sound/mBudgeAttack1.wav", 2, true},
    {222, "sound/mBudgeDie.wav", 2, true},
    {225, "sound/mDarkKnight1.wav", 2, true},
    {226, "sound/mDarkKnight2.wav", 2, true},
    {227, "sound/mDarkKnightAttack1.wav", 2, true},
    {228, "sound/mDarkKnightAttack2.wav", 2, true},
    {229, "sound/mDarkKnightDie.wav", 2, true},
    {230, "sound/mWizard1.wav", 2, true},
    {231, "sound/mWizard2.wav", 2, true},
    {232, "sound/mWizardAttack1.wav", 2, true},
    {233, "sound/mWizardAttack2.wav", 2, true},
    {234, "sound/mWizardDie.wav", 2, true},
    {235, "sound/mGiant1.wav", 2, true},
    {236, "sound/mGiant2.wav", 2, true},
    {237, "sound/mGiantAttack1.wav", 2, true},
    {238, "sound/mGiantAttack2.wav", 2, true},
    {239, "sound/mGiantDie.wav", 2, true},
    {240, "sound/mLarva1.wav", 2, true},
    {241, "sound/mLarva2.wav", 2, true},
    {245, "sound/mGhost1.wav", 2, true},
    {246, "sound/mGhost2.wav", 2, true},
    {247, "sound/mGhostAttack1.wav", 2, true},
    {248, "sound/mGhostAttack2.wav", 2, true},
    {249, "sound/mGhostDie.wav", 2, true},
    {242, "sound/mHellSpider1.wav", 2, true},
    {243, "sound/mHellSpiderAttack1.wav", 2, true},
    {244, "sound/mHellSpiderDie.wav", 2, true},
    {223, "sound/mSpider1.wav", 2, true},
    {250, "sound/mOgre1.wav", 2, true},
    {251, "sound/mOgre2.wav", 2, true},
    {252, "sound/mOgreAttack1.wav", 2, true},
    {253, "sound/mOgreAttack2.wav", 2, true},
    {254, "sound/mOgreDie.wav", 2, true},
    {255, "sound/mGorgon1.wav", 2, true},
    {256, "sound/mGorgon2.wav", 2, true},
    {257, "sound/mGorgonAttack1.wav", 2, true},
    {258, "sound/mGorgonAttack2.wav", 2, true},
    {259, "sound/mGorgonDie.wav", 2, true},
    {278, "sound/mYeti1.wav", 2, true},
    {279, "sound/mYeti2.wav", 2, true},
    {280, "sound/mYetiAttack1.wav", 2, true},
    {281, "sound/mYetiDie.wav", 2, true},
    {275, "sound/mAssassinAttack1.wav", 2, true},
    {276, "sound/mAssassinAttack2.wav", 2, true},
    {277, "sound/mAssassinDie.wav", 2, true},
    {260, "sound/mIceMonster1.wav", 2, true},
    {261, "sound/mIceMonster2.wav", 2, true},
    {262, "sound/mIceMonsterDie.wav", 2, true},
    {266, "sound/mHomord1.wav", 2, true},
    {267, "sound/mHomord2.wav", 2, true},
    {268, "sound/mHomordAttack1.wav", 2, true},
    {269, "sound/mHomordDie.wav", 2, true},
    {263, "sound/mWorm1.wav", 2, true},
    {264, "sound/mWorm2.wav", 2, true},
    {265, "sound/mWormDie.wav", 2, true},
    {270, "sound/mIceQueen1.wav", 2, true},
    {271, "sound/mIceQueen2.wav", 2, true},
    {272, "sound/mIceQueenAttack1.wav", 2, true},
    {273, "sound/mIceQueenAttack2.wav", 2, true},
    {274, "sound/mIceQueenDie.wav", 2, true},
    {282, "sound/mGoblin1.wav", 2, true},
    {283, "sound/mGoblin2.wav", 2, true},
    {284, "sound/mGoblinAttack1.wav", 2, true},
    {285, "sound/mGoblinAttack2.wav", 2, true},
    {286, "sound/mGoblinDie.wav", 2, true},
    {287, "sound/mScorpion1.wav", 2, true},
    {288, "sound/mScorpion2.wav", 2, true},
    {289, "sound/mScorpionAttack1.wav", 2, true},
    {290, "sound/mScorpionAttack2.wav", 2, true},
    {291, "sound/mScorpionDie.wav", 2, true},
    {292, "sound/mBeetle1.wav", 2, true},
    {293, "sound/mBeetleAttack1.wav", 2, true},
    {294, "sound/mBeetleDie.wav", 2, true},
    {295, "sound/mHunter1.wav", 2, true},
    {296, "sound/mHunter2.wav", 2, true},
    {297, "sound/mHunterAttack1.wav", 2, true},
    {298, "sound/mHunterAttack2.wav", 2, true},
    {299, "sound/mHunterDie.wav", 2, true},
    {300, "sound/mWoodMon1.wav", 2, true},
    {301, "sound/mWoodMon2.wav", 2, true},
    {302, "sound/mWoodMonAttack1.wav", 2, true},
    {303, "sound/mWoodMonAttack2.wav", 2, true},
    {304, "sound/mWoodMonDie.wav", 2, true},
    {305, "sound/mArgon1.wav", 2, true},
    {306, "sound/mArgon2.wav", 2, true},
    {307, "sound/mArgonAttack1.wav", 2, true},
    {308, "sound/mArgonAttack2.wav", 2, true},
    {309, "sound/mArgonDie.wav", 2, true},
    {310, "sound/mGolem1.wav", 2, true},
    {311, "sound/mGolem2.wav", 2, true},
    {312, "sound/mGolemAttack1.wav", 2, true},
    {313, "sound/mGolemAttack2.wav", 2, true},
    {314, "sound/mGolemDie.wav", 2, true},
    {315, "sound/mYeti1.wav", 2, true},
    {316, "sound/mSatanAttack1.wav", 2, true},
    {317, "sound/mYetiDie.wav", 2, true},
    {318, "sound/mBalrog1.wav", 2, true},
    {319, "sound/mBalrog2.wav", 2, true},
    {320, "sound/mWizardAttack2.wav", 2, true},
    {321, "sound/mGorgonAttack2.wav", 2, true},
    {322, "sound/mBalrogDie.wav", 2, true},
    {323, "sound/mShadow1.wav", 2, true},
    {324, "sound/mShadow2.wav", 2, true},
    {325, "sound/mShadowAttack1.wav", 2, true},
    {326, "sound/mShadowAttack2.wav", 2, true},
    {327, "sound/mShadowDie.wav", 2, true},
    {333, "sound/mYeti1.wav", 2, true},
    {334, "sound/mBullAttack1.wav", 2, true},
    {335, "sound/mYetiDie.wav", 2, true},
    {336, "sound/mBali1.wav", 2, true},
    {337, "sound/mBali2.wav", 2, true},
    {338, "sound/mBaliAttack1.wav", 2, true},
    {339, "sound/mBaliAttack2.wav", 2, true},
    {340, "sound/mBahamut1.wav", 2, true},
    {341, "sound/mYeti1.wav", 2, true},
    {342, "sound/mBepar1.wav", 2, true},
    {343, "sound/mBepar2.wav", 2, true},
    {344, "sound/mBalrog1.wav", 2, true},
    {345, "sound/mValkyrie1.wav", 2, true},
    {346, "sound/mBaliAttack2.wav", 2, true},
    {347, "sound/mValkyrieDie.wav", 2, true},
    {348, "sound/mLizardKing1.wav", 2, true},
    {349, "sound/mLizardKing2.wav", 2, true},
    {350, "sound/mGorgonDie.wav", 2, true},
    {351, "sound/mHydra1.wav", 2, true},
    {352, "sound/mHydraAttack1.wav", 2, true},
    {353, "sound/iron1.wav", 2, true},
    {354, "sound/iron_attack1.wav", 2, true},
    {355, "sound/jaikan1.wav", 2, true},
    {356, "sound/jaikan2.wav", 2, true},
    {357, "sound/jaikan_attack1.wav", 2, true},
    {358, "sound/jaikan_attack2.wav", 2, true},
    {359, "sound/jaikan_die.wav", 2, true},
    {360, "sound/blood1.wav", 2, true},
    {361, "sound/blood_attack1.wav", 2, true},
    {362, "sound/blood_attack2.wav", 2, true},
    {363, "sound/blood_die.wav", 2, true},
    {364, "sound/death1.wav", 2, true},
    {365, "sound/death_attack1.wav", 2, true},
    {366, "sound/death_die.wav", 2, true},
    {367, "sound/mutant1.wav", 2, true},
    {368, "sound/mutant2.wav", 2, true},
    {369, "sound/mutant_attack1.wav", 2, true},
    {372, "sound/mOrcArcherAttack1.wav", 2, true},
    {214, "sound/mBullDie.wav", 2, true},
    {296, "sound/mHunter2.wav", 2, true},
    {214, "sound/mBullDie.wav", 2, true},
    {371, "sound/mOrcCapAttack1.wav", 2, true},
    {370, "sound/mCursedKing1.wav", 2, true},
    {374, "sound/mCursedKing2.wav", 2, true},
    {373, "sound/mCursedKingDie1.wav", 2, true},
    {387, "sound/mMolt1.wav", 2, true},
    {388, "sound/mMoltAttack1.wav", 2, true},
    {389, "sound/mMoltDie.wav", 2, true},
    {385, "sound/mAlquamosAttack1.wav", 2, true},
    {386, "sound/mAlquamosDie.wav", 2, true},
    {381, "sound/mRainner1.wav", 2, true},
    {382, "sound/mRainnerAttack1.wav", 2, true},
    {383, "sound/mRainnerDie.wav", 2, true},
    {390, "sound/mMegaCrust1.wav", 2, true},
    {391, "sound/mMegaCrustAttack1.wav", 2, true},
    {392, "sound/mMegaCrustDie.wav", 2, true},
    {378, "sound/mPhantom1.wav", 2, true},
    {379, "sound/mPhantomAttack1.wav", 2, true},
    {380, "sound/mPhantomDie.wav", 2, true},
    {375, "sound/mDrakan1.wav", 2, true},
    {376, "sound/mDrakanAttack1.wav", 2, true},
    {377, "sound/mDrakanDie.wav", 2, true},
    {393, "sound/mPhoenix1.wav", 2, true},
    {394, "sound/mPhoenix1.wav", 2, true},
    {395, "sound/mPhoenixAttack1.wav", 2, true},
    {402, "sound/mRedSkull.wav", 2, true},
    {403, "sound/mRedSkullDie.wav", 2, true},
    {404, "sound/mRedSkullAttack.wav", 2, true},
    {398, "sound/mHunter2.wav", 2, true},
    {401, "sound/mGhaintOrgerDie.wav", 2, true},
    {214, "sound/mBullDie.wav", 2, true},
    {398, "sound/mHunter2.wav", 2, true},
    {399, "sound/mBlackSkullDie.wav", 2, true},
    {400, "sound/mBlackSkullAttack.wav", 2, true},
    {396, "sound/mMagicSkull.wav", 2, true},
    {397, "sound/mMagicSkull.wav", 2, true},
    {405, "sound/mDAngelIdle.wav", 2, true},
    {406, "sound/mDAngelAttack.wav", 2, true},
    {407, "sound/mDAngelDeath.wav", 2, true},
    {442, "sound/mKundunIdle.wav", 2, true},
    {443, "sound/mKundunAttack1.wav", 2, true},
    {444, "sound/mKundunAttack2.wav", 2, true},
    {408, "sound/mBSoldierIdle1.wav", 2, true},
    {409, "sound/mBSoldierIdle2.wav", 2, true},
    {410, "sound/mBSoldierAttack1.wav", 2, true},
    {411, "sound/mBSoldierAttack2.wav", 2, true},
    {412, "sound/mBSoldierDeath.wav", 2, true},
    {413, "sound/mEsisIdle.wav", 2, true},
    {414, "sound/mEsisAttack1.wav", 2, true},
    {415, "sound/mEsisAttack2.wav", 2, true},
    {416, "sound/mEsisDeath.wav", 2, true},
    {417, "sound/mDsIdle1.wav", 2, true},
    {418, "sound/mDsIdle2.wav", 2, true},
    {419, "sound/mDsAttack1.wav", 2, true},
    {420, "sound/mDsAttack2.wav", 2, true},
    {421, "sound/mDsDeath.wav", 2, true},
    {422, "sound/mLsIdle1.wav", 2, true},
    {423, "sound/mLsIdle2.wav", 2, true},
    {424, "sound/mLsAttack1.wav", 2, true},
    {425, "sound/mLsAttack2.wav", 2, true},
    {426, "sound/mLsDeath.wav", 2, true},
    {427, "sound/mNecronIdle1.wav", 2, true},
    {428, "sound/mNecronIdle2.wav", 2, true},
    {429, "sound/mNecronAttack1.wav", 2, true},
    {430, "sound/mNecronAttack2.wav", 2, true},
    {431, "sound/mNecronDeath.wav", 2, true},
    {432, "sound/mSvIdle1.wav", 2, true},
    {433, "sound/mSvIdle2.wav", 2, true},
    {434, "sound/mSvAttack1.wav", 2, true},
    {435, "sound/mSvAttack2.wav", 2, true},
    {436, "sound/mSvDeath.wav", 2, true},
    {437, "sound/mLvIdle1.wav", 2, true},
    {438, "sound/mLvIdle2.wav", 2, true},
    {439, "sound/mLvAttack1.wav", 2, true},
    {440, "sound/mLvAttack2.wav", 2, true},
    {441, "sound/mLvDeath.wav", 2, true},
    {371, "sound/mOrcCapAttack1.wav", 2, true},
    {372, "sound/mOrcArcherAttack1.wav", 2, true},
    {442, "sound/battlecastle/oCDoorDis.wav", 2, true},
    {443, "sound/battlecastle/m_BowMercAttack.wav", 2, true},
    {444, "sound/battlecastle/m_BowMercDeath.wav", 2, true},
    {445, "sound/battlecastle/m_SpearMercAttack.wav", 2, true},
    {446, "sound/battlecastle/m_SpearMercDeath.wav", 2, true},
}};

[[nodiscard]] constexpr bool IsLowerLetter(char character)
{
    return character >= 'a' && character <= 'z';
}

[[nodiscard]] constexpr bool IsUpperLetter(char character)
{
    return character >= 'A' && character <= 'Z';
}

// MuRet's (ADR 0037): a file's volume group by MU's prefixes, a small letter before a capital: `a` for the ambience
// (aWind, aBird1) and `i` for the interface (iDuelWindow); any other prefix is an effect (mKundunAmbient1 is a
// monster's). Without a prefix, the ambience has "ambi" in its name (RanAmbi1, aida_ambi) or is desert.wav.
[[nodiscard]] constexpr Audio::SoundGroup GroupOfFile(std::string_view path)
{
    const std::string_view name = path.substr(path.find_last_of("/\\") + 1);
    if (name.size() >= 2 && IsLowerLetter(name[0]) && IsUpperLetter(name[1]))
    {
        if (name[0] == 'a')
            return Audio::SoundGroup::Ambience;
        return name[0] == 'i' ? Audio::SoundGroup::Interface : Audio::SoundGroup::Effects;
    }
    const bool ambient = name.find("ambi") != std::string_view::npos || name.find("Ambi") != std::string_view::npos ||
                         name == "desert.wav";
    return ambient ? Audio::SoundGroup::Ambience : Audio::SoundGroup::Effects;
}

[[nodiscard]] constexpr CatalogRecords GroupedByFileName(CatalogRecords records)
{
    for (Audio::SoundDefinition& record : records)
        record.group = GroupOfFile(record.path);
    return records;
}

constexpr CatalogRecords Catalog = GroupedByFileName(NativeCatalog);

struct WorldSoundSet
{
    Maps::MapId firstMap;
    Maps::MapId lastMap;
    Maps::MapId additionalMap;
    std::size_t firstSound;
    std::size_t soundCount;
};

// 0x616ec0's branches. The offsets point into Catalog; Kalima maps 24..29 and 36 share calls.
constexpr std::array<WorldSoundSet, 7> WorldSoundSets{{
    {Maps::FirstBloodCastleMap, Maps::LastBloodCastleMap, Maps::NoMap, 150, 1},
    {Maps::FirstChaosCastleMap, Maps::LastChaosCastleMap, Maps::NoMap, 151, 1},
    {Maps::FirstKalimaMap, Maps::LastKalimaMap, Maps::SeventhKalimaMap, 152, 15},
    {Maps::CastleSiegeMap, Maps::CastleSiegeMap, Maps::NoMap, 167, 26},
    {Maps::LandOfTrialsMap, Maps::LandOfTrialsMap, Maps::NoMap, 193, 32},
    {Maps::AidaMap, Maps::AidaMap, Maps::NoMap, 225, 34},
    {Maps::CrywolfMap, Maps::CrywolfMap, Maps::NoMap, 259, 55},
}};

[[nodiscard]] char FoldPathCharacter(char character)
{
    auto folded = static_cast<unsigned char>(character);
    if (folded == '\\')
        return '/';
    if (folded >= 'A' && folded <= 'Z')
        folded = static_cast<unsigned char>(folded + ('a' - 'A'));
    return static_cast<char>(folded);
}

[[nodiscard]] bool PathsMatch(std::string_view left, std::string_view right)
{
    if (left.size() != right.size())
        return false;

    for (std::size_t index = 0; index < left.size(); ++index)
    {
        if (FoldPathCharacter(left[index]) != FoldPathCharacter(right[index]))
            return false;
    }
    return true;
}

} // namespace

std::optional<Audio::SoundDefinition> FindSound(std::int32_t id)
{
    for (const Audio::SoundDefinition& sound : Catalog)
    {
        if (sound.id == id)
            return sound;
    }
    return std::nullopt;
}

std::optional<Audio::SoundDefinition> FindSound(std::int32_t id, std::string_view path)
{
    for (const Audio::SoundDefinition& sound : Catalog)
    {
        if (sound.id == id && PathsMatch(sound.path, path))
            return sound;
    }
    return std::nullopt;
}

std::span<const Audio::SoundDefinition> StartupSounds()
{
    return {Catalog.data(), StartupSoundCount};
}

std::span<const Audio::SoundDefinition> WorldSoundsForMap(Maps::MapId map)
{
    for (const WorldSoundSet& set : WorldSoundSets)
    {
        if ((map >= set.firstMap && map <= set.lastMap) ||
            (Maps::Number(set.additionalMap) >= 0 && map == set.additionalMap))
            return {Catalog.data() + set.firstSound, set.soundCount};
    }
    return {};
}

namespace
{
class GameCatalog final : public Audio::ISoundCatalog
{
public:
    [[nodiscard]] std::optional<Audio::SoundDefinition> Find(std::int32_t id, std::string_view path) const override
    {
        return FindSound(id, path);
    }

    [[nodiscard]] std::span<const Audio::SoundDefinition> StartupSounds() const override
    {
        return Sound::StartupSounds();
    }
};
} // namespace

const Audio::ISoundCatalog& GameSoundCatalog()
{
    static const GameCatalog catalog{};
    return catalog;
}
} // namespace Client::Sound
