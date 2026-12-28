// Skill class constructors and ramp init (skill module).
// Generated from output/champions-of-norrath-upstream by /tmp/gen_skill2.py; replay-checked.
#include "halogen_grind.h"

namespace {

using halogen::grind::Guest;

// Skill object fields (offsets from the generated constructors).
constexpr uint32_t kSkillDataPtr = 0x0;     // void *skill data table
constexpr uint32_t kSkillField4 = 0x4;      // int, 0/1/7 per class
constexpr uint32_t kSkillField8 = 0x8;      // int, 0 or 7
constexpr uint32_t kSkillParam = 0xc;       // short parameter, 0x1E for most classes
constexpr uint32_t kSkillVtablePtr = 0x60;  // void *_vt$9SkillX vtable pointer

constexpr uint32_t kSkillShockVtable = 0x450740; // _vt$10SkillShock
constexpr uint32_t kSkillShockData = 0x486100; // skill data table
constexpr uint32_t kSkillGroundPoundVtable = 0x4507d0; // _vt$16SkillGroundPound
constexpr uint32_t kSkillGroundPoundData = 0x477908; // skill data table
constexpr uint32_t kSkillChargeVtable = 0x450860; // _vt$11SkillCharge
constexpr uint32_t kSkillChargeData = 0x486150; // skill data table
constexpr uint32_t kSkillDiseaseBoltVtable = 0x4509b0; // _vt$16SkillDiseaseBolt
constexpr uint32_t kSkillDiseaseBoltData = 0x477af0; // skill data table
constexpr uint32_t kSkillDiseaseTrailVtable = 0x450ad0; // _vt$17SkillDiseaseTrail
constexpr uint32_t kSkillDiseaseTrailData = 0x477bb8; // skill data table
constexpr uint32_t kSkillDiseaseShieldVtable = 0x450b90; // _vt$18SkillDiseaseShield
constexpr uint32_t kSkillDiseaseShieldData = 0x477c98; // skill data table
constexpr uint32_t kSkillDarknessVtable = 0x450e00; // _vt$13SkillDarkness
constexpr uint32_t kSkillDarknessData = 0x477d50; // skill data table
constexpr uint32_t kSkillConvertEnemyVtable = 0x450e90; // _vt$17SkillConvertEnemy
constexpr uint32_t kSkillConvertEnemyData = 0x477de0; // skill data table
constexpr uint32_t kSkillConvertUndeadVtable = 0x450f50; // _vt$18SkillConvertUndead
constexpr uint32_t kSkillConvertUndeadData = 0x477e78; // skill data table
constexpr uint32_t kSkillFireStormVtable = 0x4512b0; // _vt$14SkillFireStorm
constexpr uint32_t kSkillFireStormData = 0x4780d0; // skill data table
constexpr uint32_t kSkillFireFlaresVtable = 0x451a30; // _vt$15SkillFireFlares
constexpr uint32_t kSkillFireFlaresData = 0x478600; // skill data table
constexpr uint32_t kSkillBashVtable = 0x451bb0; // _vt$9SkillBash
constexpr uint32_t kSkillBashData = 0x4862f0; // skill data table
constexpr uint32_t kSkillBlessedVtable = 0x451c40; // _vt$12SkillBlessed
constexpr uint32_t kSkillBlessedData = 0x486310; // skill data table
constexpr uint32_t kSkillMinorHealingVtable = 0x451d30; // _vt$17SkillMinorHealing
constexpr uint32_t kSkillMinorHealingData = 0x4787f8; // skill data table
constexpr uint32_t kSkillSummonSkeletonVtable = 0x451e80; // _vt$19SkillSummonSkeleton
constexpr uint32_t kSkillSummonSkeletonData = 0x478a60; // skill data table
constexpr uint32_t kSkillLightningWeaponsVtable = 0x451f40; // _vt$21SkillLightningWeapons
constexpr uint32_t kSkillLightningWeaponsData = 0x478b10; // skill data table
constexpr uint32_t kSkillFireWeaponsVtable = 0x452000; // _vt$16SkillFireWeapons
constexpr uint32_t kSkillFireWeaponsData = 0x478bd8; // skill data table
constexpr uint32_t kSkillColdWeaponsVtable = 0x4520c0; // _vt$16SkillColdWeapons
constexpr uint32_t kSkillColdWeaponsData = 0x478c88; // skill data table
constexpr uint32_t kSkillRootVtable = 0x4521b0; // _vt$9SkillRoot
constexpr uint32_t kSkillRootData = 0x4863b8; // skill data table
constexpr uint32_t kSkillCriticalHitVtable = 0x452270; // _vt$16SkillCriticalHit
constexpr uint32_t kSkillCriticalHitData = 0x478d88; // skill data table
constexpr uint32_t kSkillHolyShieldVtable = 0x452330; // _vt$15SkillHolyShield
constexpr uint32_t kSkillHolyShieldData = 0x478e08; // skill data table
constexpr uint32_t kSkillHealingVtable = 0x452480; // _vt$12SkillHealing
constexpr uint32_t kSkillHealingData = 0x486410; // skill data table
constexpr uint32_t kSkillUndeadShieldVtable = 0x4525d0; // _vt$17SkillUndeadShield
constexpr uint32_t kSkillUndeadShieldData = 0x479030; // skill data table
constexpr uint32_t kSkillHolyStrikeVtable = 0x452750; // _vt$15SkillHolyStrike
constexpr uint32_t kSkillHolyStrikeData = 0x479100; // skill data table
constexpr uint32_t kSkillShockOfFireVtable = 0x4527e0; // _vt$16SkillShockOfFire
constexpr uint32_t kSkillShockOfFireData = 0x479188; // skill data table
constexpr uint32_t kSkillFrostStormVtable = 0x452870; // _vt$15SkillFrostStorm
constexpr uint32_t kSkillFrostStormData = 0x479208; // skill data table
constexpr uint32_t kSkillHammerOfWrathVtable = 0x452990; // _vt$18SkillHammerOfWrath
constexpr uint32_t kSkillHammerOfWrathData = 0x4793d8; // skill data table
constexpr uint32_t kSkillBlindingLightVtable = 0x452cf0; // _vt$18SkillBlindingLight
constexpr uint32_t kSkillBlindingLightData = 0x479658; // skill data table
constexpr uint32_t kSkillRepulseUndeadVtable = 0x452db0; // _vt$18SkillRepulseUndead
constexpr uint32_t kSkillRepulseUndeadData = 0x479708; // skill data table
constexpr uint32_t kSkillDismissUndeadVtable = 0x452e40; // _vt$18SkillDismissUndead
constexpr uint32_t kSkillDismissUndeadData = 0x479800; // skill data table
constexpr uint32_t kSkillShockOfFrostVtable = 0x452ff0; // _vt$17SkillShockOfFrost
constexpr uint32_t kSkillShockOfFrostData = 0x4798d0; // skill data table
constexpr uint32_t kSkillPoisonRainVtable = 0x4531a0; // _vt$15SkillPoisonRain
constexpr uint32_t kSkillPoisonRainData = 0x4799b8; // skill data table
constexpr uint32_t kSkillClericRootVtable = 0x453450; // _vt$15SkillClericRoot
constexpr uint32_t kSkillClericRootData = 0x479a50; // skill data table
constexpr uint32_t kSkillEntangleVtable = 0x453510; // _vt$13SkillEntangle
constexpr uint32_t kSkillEntangleData = 0x479ac8; // skill data table
constexpr uint32_t kSkillRangerCriticalHitVtable = 0x4535d0; // _vt$22SkillRangerCriticalHit
constexpr uint32_t kSkillRangerCriticalHitData = 0x479b30; // skill data table
constexpr uint32_t kSkillShieldBashVtable = 0x453690; // _vt$15SkillShieldBash
constexpr uint32_t kSkillShieldBashData = 0x479bf0; // skill data table
constexpr uint32_t kSkillCycloneVtable = 0x451040; // _vt$12SkillCyclone
constexpr uint32_t kSkillCycloneData = 0x486208; // skill data table
constexpr uint32_t kSkillHarmTouchVtable = 0x451100; // _vt$14SkillHarmTouch
constexpr uint32_t kSkillHarmTouchData = 0x477fd0; // skill data table
constexpr uint32_t kSkillFireArrowVtable = 0x451400; // _vt$14SkillFireArrow
constexpr uint32_t kSkillFireArrowData = 0x478188; // skill data table
constexpr uint32_t kSkillColdArrowVtable = 0x451520; // _vt$14SkillColdArrow
constexpr uint32_t kSkillColdArrowData = 0x478238; // skill data table
constexpr uint32_t kSkillPoisonArrowVtable = 0x451640; // _vt$16SkillPoisonArrow
constexpr uint32_t kSkillPoisonArrowData = 0x4782e8; // skill data table
constexpr uint32_t kSkillMultiFireVtable = 0x451760; // _vt$14SkillMultiFire
constexpr uint32_t kSkillMultiFireData = 0x4783b8; // skill data table
constexpr uint32_t kSkillExplodeArrowVtable = 0x451880; // _vt$17SkillExplodeArrow
constexpr uint32_t kSkillExplodeArrowData = 0x478478; // skill data table
constexpr uint32_t kSkillArcheryVtable = 0x451910; // _vt$12SkillArchery
constexpr uint32_t kSkillArcheryData = 0x4862b0; // skill data table
constexpr uint32_t kSkillRiposteVtable = 0x451af0; // _vt$12SkillRiposte
constexpr uint32_t kSkillRiposteData = 0x4862e0; // skill data table
constexpr uint32_t kSkillAncestralCallVtable = 0x451df0; // _vt$18SkillAncestralCall
constexpr uint32_t kSkillAncestralCallData = 0x478890; // skill data table
constexpr uint32_t kSkillDodgeVtable = 0x4523c0; // _vt$10SkillDodge
constexpr uint32_t kSkillDodgeData = 0x486400; // skill data table
constexpr uint32_t kSkillConeOfFrostVtable = 0x452540; // _vt$16SkillConeOfFrost
constexpr uint32_t kSkillConeOfFrostData = 0x478f80; // skill data table
constexpr uint32_t kSkillConeOfFireVtable = 0x452a50; // _vt$15SkillConeOfFire
constexpr uint32_t kSkillConeOfFireData = 0x4794b0; // skill data table
constexpr uint32_t kSkillRegenerationVtable = 0x452b10; // _vt$17SkillRegeneration
constexpr uint32_t kSkillRegenerationData = 0x479530; // skill data table
constexpr uint32_t kSkillWizardBeamVtable = 0x452ba0; // _vt$15SkillWizardBeam
constexpr uint32_t kSkillWizardBeamData = 0x4795c0; // skill data table
constexpr uint32_t kSkillLifeTapVtable = 0x453080; // _vt$12SkillLifeTap
constexpr uint32_t kSkillLifeTapData = 0x486530; // skill data table

constexpr uint32_t kSkillRampRate1 = 0x482600; // float read by Skill*::initRamps (gp - 0x53f0)
constexpr uint32_t kSkillRampRate2 = 0x482604; // float read by Skill*::initRamps (gp - 0x53ec)
constexpr uint32_t kSkillRampRate3 = 0x482608; // float read by Skill*::initRamps (gp - 0x53e8)
constexpr uint32_t kSkillRampRate4 = 0x48260c; // float read by Skill*::initRamps (gp - 0x53e4)
constexpr uint32_t kSkillRampRate5 = 0x482610; // float read by Skill*::initRamps (gp - 0x53e0)
constexpr uint32_t kSkillRampRate6 = 0x4826b4; // float read by Skill*::initRamps (gp - 0x533c)
constexpr uint32_t kSkillRampRate7 = 0x4826b8; // float read by Skill*::initRamps (gp - 0x5338)
constexpr uint32_t kSkillRampRate8 = 0x4826bc; // float read by Skill*::initRamps (gp - 0x5334)
constexpr uint32_t kSkillRampRate9 = 0x4826c0; // float read by Skill*::initRamps (gp - 0x5330)
constexpr uint32_t kSkillRampRate10 = 0x48270c; // float read by Skill*::initRamps (gp - 0x52e4)
constexpr uint32_t kSkillRampRate11 = 0x482710; // float read by Skill*::initRamps (gp - 0x52e0)
constexpr uint32_t kSkillRampRate12 = 0x482714; // float read by Skill*::initRamps (gp - 0x52dc)
constexpr uint32_t kSkillRampRate13 = 0x482718; // float read by Skill*::initRamps (gp - 0x52d8)
constexpr uint32_t kSkillRampRate14 = 0x48271c; // float read by Skill*::initRamps (gp - 0x52d4)
constexpr uint32_t kSkillRampRate15 = 0x482734; // float read by Skill*::initRamps (gp - 0x52bc)
constexpr uint32_t kSkillRampRate16 = 0x482738; // float read by Skill*::initRamps (gp - 0x52b8)
constexpr uint32_t kSkillRampRate17 = 0x48273c; // float read by Skill*::initRamps (gp - 0x52b4)
constexpr uint32_t kSkillRampRate18 = 0x482754; // float read by Skill*::initRamps (gp - 0x529c)
constexpr uint32_t kSkillRampRate19 = 0x4827a0; // float read by Skill*::initRamps (gp - 0x5250)
constexpr uint32_t kSkillRampRate20 = 0x4827a4; // float read by Skill*::initRamps (gp - 0x524c)
constexpr uint32_t kSkillRampRate21 = 0x4827a8; // float read by Skill*::initRamps (gp - 0x5248)
constexpr uint32_t kSkillRampRate22 = 0x4827ac; // float read by Skill*::initRamps (gp - 0x5244)
constexpr uint32_t kSkillRampRate23 = 0x4827cc; // float read by Skill*::initRamps (gp - 0x5224)
constexpr uint32_t kSkillRampRate24 = 0x4827d0; // float read by Skill*::initRamps (gp - 0x5220)
constexpr uint32_t kSkillRampRate25 = 0x4827d4; // float read by Skill*::initRamps (gp - 0x521c)
constexpr uint32_t kSkillRampRate26 = 0x4827d8; // float read by Skill*::initRamps (gp - 0x5218)
constexpr uint32_t kSkillRampRate27 = 0x4827dc; // float read by Skill*::initRamps (gp - 0x5214)
constexpr uint32_t kSkillRampRate28 = 0x4827f8; // float read by Skill*::initRamps (gp - 0x51f8)
constexpr uint32_t kSkillRampRate29 = 0x4827fc; // float read by Skill*::initRamps (gp - 0x51f4)
constexpr uint32_t kSkillRampRate30 = 0x482800; // float read by Skill*::initRamps (gp - 0x51f0)
constexpr uint32_t kSkillRampRate31 = 0x48281c; // float read by Skill*::initRamps (gp - 0x51d4)
constexpr uint32_t kSkillRampRate32 = 0x482820; // float read by Skill*::initRamps (gp - 0x51d0)
constexpr uint32_t kSkillRampRate33 = 0x482824; // float read by Skill*::initRamps (gp - 0x51cc)
constexpr uint32_t kSkillRampRate34 = 0x482880; // float read by Skill*::initRamps (gp - 0x5170)
constexpr uint32_t kSkillRampRate35 = 0x482884; // float read by Skill*::initRamps (gp - 0x516c)
constexpr uint32_t kSkillRampRate36 = 0x482888; // float read by Skill*::initRamps (gp - 0x5168)
constexpr uint32_t kSkillRampRate37 = 0x48288c; // float read by Skill*::initRamps (gp - 0x5164)
constexpr uint32_t kSkillRampRate38 = 0x4828a8; // float read by Skill*::initRamps (gp - 0x5148)
constexpr uint32_t kSkillRampRate39 = 0x4828ac; // float read by Skill*::initRamps (gp - 0x5144)
constexpr uint32_t kSkillRampRate40 = 0x4828b0; // float read by Skill*::initRamps (gp - 0x5140)
constexpr uint32_t kSkillRampRate41 = 0x4828b4; // float read by Skill*::initRamps (gp - 0x513c)
constexpr uint32_t kSkillRampRate42 = 0x482920; // float read by Skill*::initRamps (gp - 0x50d0)
constexpr uint32_t kSkillRampRate43 = 0x482924; // float read by Skill*::initRamps (gp - 0x50cc)
constexpr uint32_t kSkillRampRate44 = 0x482950; // float read by Skill*::initRamps (gp - 0x50a0)
constexpr uint32_t kSkillRampRate45 = 0x482954; // float read by Skill*::initRamps (gp - 0x509c)
constexpr uint32_t kSkillRampRate46 = 0x482958; // float read by Skill*::initRamps (gp - 0x5098)
constexpr uint32_t kSkillRampRate47 = 0x48295c; // float read by Skill*::initRamps (gp - 0x5094)
constexpr uint32_t kSkillRampRate48 = 0x482988; // float read by Skill*::initRamps (gp - 0x5068)
constexpr uint32_t kSkillRampRate49 = 0x48298c; // float read by Skill*::initRamps (gp - 0x5064)
constexpr uint32_t kSkillRampRate50 = 0x482990; // float read by Skill*::initRamps (gp - 0x5060)
constexpr uint32_t kSkillRampRate51 = 0x482994; // float read by Skill*::initRamps (gp - 0x505c)
constexpr uint32_t kSkillRampRate52 = 0x482998; // float read by Skill*::initRamps (gp - 0x5058)
constexpr uint32_t kSkillRampRate53 = 0x4829b4; // float read by Skill*::initRamps (gp - 0x503c)
constexpr uint32_t kSkillRampRate54 = 0x4829b8; // float read by Skill*::initRamps (gp - 0x5038)
constexpr uint32_t kSkillRampRate55 = 0x4829bc; // float read by Skill*::initRamps (gp - 0x5034)
constexpr uint32_t kSkillRampRate56 = 0x4829c0; // float read by Skill*::initRamps (gp - 0x5030)
constexpr uint32_t kSkillRampRate57 = 0x4829c4; // float read by Skill*::initRamps (gp - 0x502c)
constexpr uint32_t kSkillRampRate58 = 0x4829c8; // float read by Skill*::initRamps (gp - 0x5028)
constexpr uint32_t kSkillRampRate59 = 0x4829f0; // float read by Skill*::initRamps (gp - 0x5000)
constexpr uint32_t kSkillRampRate60 = 0x4829f4; // float read by Skill*::initRamps (gp - 0x4ffc)
constexpr uint32_t kSkillRampRate61 = 0x4829f8; // float read by Skill*::initRamps (gp - 0x4ff8)
constexpr uint32_t kSkillRampRate62 = 0x4829fc; // float read by Skill*::initRamps (gp - 0x4ff4)
constexpr uint32_t kSkillRampRate63 = 0x482a00; // float read by Skill*::initRamps (gp - 0x4ff0)
constexpr uint32_t kSkillRampRate64 = 0x482a18; // float read by Skill*::initRamps (gp - 0x4fd8)
constexpr uint32_t kSkillRampRate65 = 0x482a1c; // float read by Skill*::initRamps (gp - 0x4fd4)
constexpr uint32_t kSkillRampRate66 = 0x482a20; // float read by Skill*::initRamps (gp - 0x4fd0)
constexpr uint32_t kSkillRampRate67 = 0x482a24; // float read by Skill*::initRamps (gp - 0x4fcc)
constexpr uint32_t kSkillRampRate68 = 0x482a2c; // float read by Skill*::initRamps (gp - 0x4fc4)
constexpr uint32_t kSkillRampRate69 = 0x482a84; // float read by Skill*::initRamps (gp - 0x4f6c)
constexpr uint32_t kSkillRampRate70 = 0x482a88; // float read by Skill*::initRamps (gp - 0x4f68)
constexpr uint32_t kSkillRampRate71 = 0x482a8c; // float read by Skill*::initRamps (gp - 0x4f64)
constexpr uint32_t kSkillRampRate72 = 0x482a90; // float read by Skill*::initRamps (gp - 0x4f60)
constexpr uint32_t kSkillRampRate73 = 0x482aa0; // float read by Skill*::initRamps (gp - 0x4f50)
constexpr uint32_t kSkillRampRate74 = 0x482ab8; // float read by Skill*::initRamps (gp - 0x4f38)
constexpr uint32_t kSkillRampRate75 = 0x482abc; // float read by Skill*::initRamps (gp - 0x4f34)
constexpr uint32_t kSkillRampRate76 = 0x482ac0; // float read by Skill*::initRamps (gp - 0x4f30)
constexpr uint32_t kSkillRampRate77 = 0x482ac4; // float read by Skill*::initRamps (gp - 0x4f2c)
constexpr uint32_t kSkillRampRate78 = 0x482ae8; // float read by Skill*::initRamps (gp - 0x4f08)
constexpr uint32_t kSkillRampRate79 = 0x482b00; // float read by Skill*::initRamps (gp - 0x4ef0)
constexpr uint32_t kSkillRampRate80 = 0x482b04; // float read by Skill*::initRamps (gp - 0x4eec)
constexpr uint32_t kSkillRampRate81 = 0x482b1c; // float read by Skill*::initRamps (gp - 0x4ed4)
constexpr uint32_t kSkillRampRate82 = 0x482b20; // float read by Skill*::initRamps (gp - 0x4ed0)
constexpr uint32_t kSkillRampRate83 = 0x482b24; // float read by Skill*::initRamps (gp - 0x4ecc)
constexpr uint32_t kSkillRampRate84 = 0x482b28; // float read by Skill*::initRamps (gp - 0x4ec8)
constexpr uint32_t kSkillRampRate85 = 0x482b2c; // float read by Skill*::initRamps (gp - 0x4ec4)
constexpr uint32_t kSkillRampRate86 = 0x482b70; // float read by Skill*::initRamps (gp - 0x4e80)
constexpr uint32_t kSkillRampRate87 = 0x482b74; // float read by Skill*::initRamps (gp - 0x4e7c)
constexpr uint32_t kSkillRampRate88 = 0x482bb0; // float read by Skill*::initRamps (gp - 0x4e40)
constexpr uint32_t kSkillRampRate89 = 0x482bb4; // float read by Skill*::initRamps (gp - 0x4e3c)
constexpr uint32_t kSkillRampRate90 = 0x482be8; // float read by Skill*::initRamps (gp - 0x4e08)
constexpr uint32_t kSkillRampRate91 = 0x482bec; // float read by Skill*::initRamps (gp - 0x4e04)
constexpr uint32_t kSkillRampRate92 = 0x482c08; // float read by Skill*::initRamps (gp - 0x4de8)
constexpr uint32_t kSkillRampRate93 = 0x482c0c; // float read by Skill*::initRamps (gp - 0x4de4)
constexpr uint32_t kSkillRampRate94 = 0x482c10; // float read by Skill*::initRamps (gp - 0x4de0)
constexpr uint32_t kSkillRampRate95 = 0x482c14; // float read by Skill*::initRamps (gp - 0x4ddc)
constexpr uint32_t kSkillRampRate96 = 0x482c28; // float read by Skill*::initRamps (gp - 0x4dc8)
constexpr uint32_t kSkillRampRate97 = 0x482c2c; // float read by Skill*::initRamps (gp - 0x4dc4)
constexpr uint32_t kSkillRampRate98 = 0x482c30; // float read by Skill*::initRamps (gp - 0x4dc0)
constexpr uint32_t kSkillRampRate99 = 0x482c34; // float read by Skill*::initRamps (gp - 0x4dbc)
constexpr uint32_t kSkillRampRate100 = 0x482c48; // float read by Skill*::initRamps (gp - 0x4da8)
constexpr uint32_t kSkillRampRate101 = 0x482c4c; // float read by Skill*::initRamps (gp - 0x4da4)
constexpr uint32_t kSkillRampRate102 = 0x482c50; // float read by Skill*::initRamps (gp - 0x4da0)
constexpr uint32_t kSkillRampRate103 = 0x482c58; // float read by Skill*::initRamps (gp - 0x4d98)
constexpr uint32_t kSkillRampRate104 = 0x482c7c; // float read by Skill*::initRamps (gp - 0x4d74)
constexpr uint32_t kSkillRampRate105 = 0x482c80; // float read by Skill*::initRamps (gp - 0x4d70)
constexpr uint32_t kSkillRampRate106 = 0x482c84; // float read by Skill*::initRamps (gp - 0x4d6c)
constexpr uint32_t kSkillRampRate107 = 0x482c88; // float read by Skill*::initRamps (gp - 0x4d68)
constexpr uint32_t kSkillRampRate108 = 0x482cbc; // float read by Skill*::initRamps (gp - 0x4d34)
constexpr uint32_t kSkillRampRate109 = 0x482cc0; // float read by Skill*::initRamps (gp - 0x4d30)
constexpr uint32_t kSkillRampRate110 = 0x482cc4; // float read by Skill*::initRamps (gp - 0x4d2c)
constexpr uint32_t kSkillRampRate111 = 0x482cc8; // float read by Skill*::initRamps (gp - 0x4d28)
constexpr uint32_t kSkillRampRate112 = 0x482cf0; // float read by Skill*::initRamps (gp - 0x4d00)
constexpr uint32_t kSkillRampRate113 = 0x482d44; // float read by Skill*::initRamps (gp - 0x4cac)
constexpr uint32_t kSkillRampRate114 = 0x482d48; // float read by Skill*::initRamps (gp - 0x4ca8)
constexpr uint32_t kSkillRampRate115 = 0x482d54; // float read by Skill*::initRamps (gp - 0x4c9c)
constexpr uint32_t kSkillRampRate116 = 0x482d58; // float read by Skill*::initRamps (gp - 0x4c98)
constexpr uint32_t kSkillRampRate117 = 0x482d5c; // float read by Skill*::initRamps (gp - 0x4c94)
constexpr uint32_t kSkillRampRate118 = 0x482d60; // float read by Skill*::initRamps (gp - 0x4c90)
constexpr uint32_t kSkillRampRate119 = 0x482d64; // float read by Skill*::initRamps (gp - 0x4c8c)
constexpr uint32_t kSkillRampRate120 = 0x482d68; // float read by Skill*::initRamps (gp - 0x4c88)
constexpr uint32_t kSkillRampRate121 = 0x482d6c; // float read by Skill*::initRamps (gp - 0x4c84)
constexpr uint32_t kSkillRampRate122 = 0x482d70; // float read by Skill*::initRamps (gp - 0x4c80)
constexpr uint32_t kSkillRampRate123 = 0x482d74; // float read by Skill*::initRamps (gp - 0x4c7c)
constexpr uint32_t kSkillRampRate124 = 0x482d78; // float read by Skill*::initRamps (gp - 0x4c78)
constexpr uint32_t kSkillRampRate125 = 0x482d7c; // float read by Skill*::initRamps (gp - 0x4c74)
constexpr uint32_t kSkillRampRate126 = 0x482d80; // float read by Skill*::initRamps (gp - 0x4c70)
constexpr uint32_t kSkillRampRate127 = 0x482d84; // float read by Skill*::initRamps (gp - 0x4c6c)
constexpr uint32_t kSkillRampRate128 = 0x482d88; // float read by Skill*::initRamps (gp - 0x4c68)
constexpr uint32_t kSkillRampRate129 = 0x482e3c; // float read by Skill*::initRamps (gp - 0x4bb4)
constexpr uint32_t kSkillRampRate130 = 0x482e40; // float read by Skill*::initRamps (gp - 0x4bb0)
constexpr uint32_t kSkillRampRate131 = 0x482ec0; // float read by Skill*::initRamps (gp - 0x4b30)
constexpr uint32_t kSkillRampRate132 = 0x482ec4; // float read by Skill*::initRamps (gp - 0x4b2c)
constexpr uint32_t kSkillRampRate133 = 0x482ee8; // float read by Skill*::initRamps (gp - 0x4b08)
constexpr uint32_t kSkillRampRate134 = 0x482f8c; // float read by Skill*::initRamps (gp - 0x4a64)
constexpr uint32_t kSkillRampRate135 = 0x482f90; // float read by Skill*::initRamps (gp - 0x4a60)
constexpr uint32_t kSkillRampRate136 = 0x482f94; // float read by Skill*::initRamps (gp - 0x4a5c)
constexpr uint32_t kSkillRampRate137 = 0x482f9c; // float read by Skill*::initRamps (gp - 0x4a54)
constexpr uint32_t kSkillRampRate138 = 0x482fa0; // float read by Skill*::initRamps (gp - 0x4a50)
constexpr uint32_t kSkillRampRate139 = 0x482ff8; // float read by Skill*::initRamps (gp - 0x49f8)
constexpr uint32_t kSkillRampRate140 = 0x482ffc; // float read by Skill*::initRamps (gp - 0x49f4)
constexpr uint32_t kSkillRampRate141 = 0x4830d8; // float read by Skill*::initRamps (gp - 0x4918)
constexpr uint32_t kSkillRampRate142 = 0x4830dc; // float read by Skill*::initRamps (gp - 0x4914)
constexpr uint32_t kSkillRampRate143 = 0x4830f8; // float read by Skill*::initRamps (gp - 0x48f8)
constexpr uint32_t kSkillRampRate144 = 0x4830fc; // float read by Skill*::initRamps (gp - 0x48f4)
constexpr uint32_t kSkillRampRate145 = 0x483100; // float read by Skill*::initRamps (gp - 0x48f0)
constexpr uint32_t kSkillRampRate146 = 0x483114; // float read by Skill*::initRamps (gp - 0x48dc)
constexpr uint32_t kSkillRampRate147 = 0x483130; // float read by Skill*::initRamps (gp - 0x48c0)
constexpr uint32_t kSkillRampRate148 = 0x483134; // float read by Skill*::initRamps (gp - 0x48bc)
constexpr uint32_t kSkillRampRate149 = 0x483138; // float read by Skill*::initRamps (gp - 0x48b8)
constexpr uint32_t kSkillRampRate150 = 0x48313c; // float read by Skill*::initRamps (gp - 0x48b4)
constexpr uint32_t kSkillRampRate151 = 0x483140; // float read by Skill*::initRamps (gp - 0x48b0)

// SkillShock::SkillShock()  (0x28d810)
void SkillShock_SkillShock(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillShockVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillShockData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillGroundPound::SkillGroundPound()  (0x290888)
void SkillGroundPound_SkillGroundPound(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillGroundPoundVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillGroundPoundData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillCharge::SkillCharge()  (0x291f98)
void SkillCharge_SkillCharge(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillChargeVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillChargeData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillDiseaseBolt::SkillDiseaseBolt()  (0x293738)
void SkillDiseaseBolt_SkillDiseaseBolt(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillDiseaseBoltVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillDiseaseBoltData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillDiseaseTrail::SkillDiseaseTrail()  (0x295428)
void SkillDiseaseTrail_SkillDiseaseTrail(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillDiseaseTrailVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillDiseaseTrailData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillDiseaseShield::SkillDiseaseShield()  (0x296760)
void SkillDiseaseShield_SkillDiseaseShield(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillDiseaseShieldVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillDiseaseShieldData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillDarkness::SkillDarkness()  (0x298150)
void SkillDarkness_SkillDarkness(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillDarknessVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillDarknessData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillConvertEnemy::SkillConvertEnemy()  (0x298a78)
void SkillConvertEnemy_SkillConvertEnemy(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x258);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillConvertEnemyVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillConvertEnemyData);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.ret();
}

// SkillConvertUndead::SkillConvertUndead()  (0x2994d0)
void SkillConvertUndead_SkillConvertUndead(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x258);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillConvertUndeadVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillConvertUndeadData);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.ret();
}

// SkillFireStorm::SkillFireStorm()  (0x29d190)
void SkillFireStorm_SkillFireStorm(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillFireStormVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillFireStormData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillFireFlares::SkillFireFlares()  (0x2a4858)
void SkillFireFlares_SkillFireFlares(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillFireFlaresVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillFireFlaresData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillBash::SkillBash()  (0x2a5d28)
void SkillBash_SkillBash(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillBashVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillBashData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillBlessed::SkillBlessed()  (0x2a6de8)
void SkillBlessed_SkillBlessed(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillBlessedVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillBlessedData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillMinorHealing::SkillMinorHealing()  (0x2a72c0)
void SkillMinorHealing_SkillMinorHealing(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillMinorHealingVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillMinorHealingData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillSummonSkeleton::SkillSummonSkeleton()  (0x2a9040)
void SkillSummonSkeleton_SkillSummonSkeleton(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillSummonSkeletonVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillSummonSkeletonData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillLightningWeapons::SkillLightningWeapons()  (0x2a9d20)
void SkillLightningWeapons_SkillLightningWeapons(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillLightningWeaponsVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillLightningWeaponsData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillFireWeapons::SkillFireWeapons()  (0x2ab390)
void SkillFireWeapons_SkillFireWeapons(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillFireWeaponsVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillFireWeaponsData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillColdWeapons::SkillColdWeapons()  (0x2ac330)
void SkillColdWeapons_SkillColdWeapons(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillColdWeaponsVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillColdWeaponsData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillRoot::SkillRoot()  (0x2ace88)
void SkillRoot_SkillRoot(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillRootVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillRootData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillCriticalHit::SkillCriticalHit()  (0x2adb70)
void SkillCriticalHit_SkillCriticalHit(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillCriticalHitVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillCriticalHitData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillHolyShield::SkillHolyShield()  (0x2ae440)
void SkillHolyShield_SkillHolyShield(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillHolyShieldVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillHolyShieldData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillHealing::SkillHealing()  (0x2af208)
void SkillHealing_SkillHealing(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillHealingVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillHealingData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillUndeadShield::SkillUndeadShield()  (0x2b11d0)
void SkillUndeadShield_SkillUndeadShield(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillUndeadShieldVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillUndeadShieldData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillHolyStrike::SkillHolyStrike()  (0x2b2cd8)
void SkillHolyStrike_SkillHolyStrike(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillHolyStrikeVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillHolyStrikeData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillShockOfFire::SkillShockOfFire()  (0x2b3170)
void SkillShockOfFire_SkillShockOfFire(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillShockOfFireVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillShockOfFireData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillFrostStorm::SkillFrostStorm()  (0x2b34e0)
void SkillFrostStorm_SkillFrostStorm(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillFrostStormVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillFrostStormData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillHammerOfWrath::SkillHammerOfWrath()  (0x2b5790)
void SkillHammerOfWrath_SkillHammerOfWrath(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillHammerOfWrathVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillHammerOfWrathData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillBlindingLight::SkillBlindingLight()  (0x2ba0e0)
void SkillBlindingLight_SkillBlindingLight(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0xb4);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillBlindingLightVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillBlindingLightData);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.ret();
}

// SkillRepulseUndead::SkillRepulseUndead()  (0x2ba600)
void SkillRepulseUndead_SkillRepulseUndead(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillRepulseUndeadVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillRepulseUndeadData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillDismissUndead::SkillDismissUndead()  (0x2bbc18)
void SkillDismissUndead_SkillDismissUndead(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillDismissUndeadVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillDismissUndeadData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillShockOfFrost::SkillShockOfFrost()  (0x2be008)
void SkillShockOfFrost_SkillShockOfFrost(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillShockOfFrostVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillShockOfFrostData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillPoisonRain::SkillPoisonRain()  (0x2bf198)
void SkillPoisonRain_SkillPoisonRain(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillPoisonRainVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillPoisonRainData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillClericRoot::SkillClericRoot()  (0x2c6158)
void SkillClericRoot_SkillClericRoot(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillClericRootVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillClericRootData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillEntangle::SkillEntangle()  (0x2c6dd0)
void SkillEntangle_SkillEntangle(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillEntangleVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillEntangleData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillRangerCriticalHit::SkillRangerCriticalHit()  (0x2c7bd0)
void SkillRangerCriticalHit_SkillRangerCriticalHit(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillRangerCriticalHitVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillRangerCriticalHitData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillShieldBash::SkillShieldBash()  (0x2c89a8)
void SkillShieldBash_SkillShieldBash(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillShieldBashVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillShieldBashData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillCyclone::SkillCyclone()  (0x29a710)
void SkillCyclone_SkillCyclone(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(12);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillField4, 0x1);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillCycloneVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillCycloneData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.ret();
}

// SkillHarmTouch::SkillHarmTouch()  (0x29aea8)
void SkillHarmTouch_SkillHarmTouch(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(12);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillHarmTouchVtable);
    g.st16(g.arg(0) + kSkillParam, 0x12c);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillHarmTouchData);
    g.st32(g.arg(0) + kSkillField8, 0x7);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillFireArrow::SkillFireArrow()  (0x29e2c8)
void SkillFireArrow_SkillFireArrow(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(12);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillField8, 0x8);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillFireArrowVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillFireArrowData);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillColdArrow::SkillColdArrow()  (0x29fb40)
void SkillColdArrow_SkillColdArrow(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(12);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillField8, 0x8);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillColdArrowVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillColdArrowData);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillPoisonArrow::SkillPoisonArrow()  (0x2a0b80)
void SkillPoisonArrow_SkillPoisonArrow(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(12);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillField8, 0x8);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillPoisonArrowVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillPoisonArrowData);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillMultiFire::SkillMultiFire()  (0x2a1bb0)
void SkillMultiFire_SkillMultiFire(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(12);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillField8, 0x8);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillMultiFireVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillMultiFireData);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillExplodeArrow::SkillExplodeArrow()  (0x2a2648)
void SkillExplodeArrow_SkillExplodeArrow(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(12);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillField8, 0x8);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillExplodeArrowVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillExplodeArrowData);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillArchery::SkillArchery()  (0x2a2b38)
void SkillArchery_SkillArchery(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(12);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillField8, 0x3);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillArcheryVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillArcheryData);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillArchery::initRamps()  (0x2a2b68)
void SkillArchery_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(12);
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate68));
    g.stf(g.arg(0) + 0x34, 1.0f);
    g.st16(g.arg(0) + 0x18, 0xf);
    g.st16(g.arg(0) + 0x20, 0x1);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x16, 0x1);
    g.ret();
}

// SkillRiposte::SkillRiposte()  (0x2a5058)
void SkillRiposte_SkillRiposte(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(12);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillField8, 0x3);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillRiposteVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillRiposteData);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillMinorHealing::initRamps()  (0x2a72f0)
void SkillMinorHealing_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(12);
    g.st16(g.arg(0) + 0x18, 0xf);
    g.stf(g.arg(0) + 0x34, g.ldf(kSkillRampRate80));
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate79));
    g.st16(g.arg(0) + 0x16, 0x1);
    g.st16(g.arg(0) + 0x20, 0xad);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.ret();
}

// SkillAncestralCall::SkillAncestralCall()  (0x2a83f0)
void SkillAncestralCall_SkillAncestralCall(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(12);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillField4, 0x1);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillAncestralCallVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillAncestralCallData);
    g.st32(g.arg(0) + kSkillField8, 0);
    g.ret();
}

// SkillDodge::SkillDodge()  (0x2ae6b8)
void SkillDodge_SkillDodge(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(12);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillField8, 0x3);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillDodgeVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillDodgeData);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillDodge::initRamps()  (0x2ae6e8)
void SkillDodge_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(12);
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate103));
    g.stf(g.arg(0) + 0x4c, 1.0f);
    g.st16(g.arg(0) + 0x38, 0x1);
    g.st16(g.arg(0) + 0x42, 0x5);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x18, 0x5);
    g.ret();
}

// SkillConeOfFrost::SkillConeOfFrost()  (0x2afca0)
void SkillConeOfFrost_SkillConeOfFrost(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(12);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillField8, 0x1);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillConeOfFrostVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillConeOfFrostData);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillConeOfFire::SkillConeOfFire()  (0x2b69e0)
void SkillConeOfFire_SkillConeOfFire(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(12);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillField8, 0x1);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillConeOfFireVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillConeOfFireData);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillRegeneration::SkillRegeneration()  (0x2b6b58)
void SkillRegeneration_SkillRegeneration(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(12);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillField8, 0x3);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillRegenerationVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillRegenerationData);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillWizardBeam::SkillWizardBeam()  (0x2b9368)
void SkillWizardBeam_SkillWizardBeam(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(12);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillField8, 0x1);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillWizardBeamVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillWizardBeamData);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillLifeTap::SkillLifeTap()  (0x2be1b8)
void SkillLifeTap_SkillLifeTap(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(12);
    g.st16(g.arg(0) + kSkillParam, 0x1e);
    g.st32(g.arg(0) + kSkillField8, 0x3);
    g.st32(g.arg(0) + kSkillVtablePtr, kSkillLifeTapVtable);
    g.st32(g.arg(0) + kSkillDataPtr, kSkillLifeTapData);
    g.st32(g.arg(0) + kSkillField4, 0);
    g.ret();
}

// SkillLifeTap::initRamps()  (0x2be1e8)
void SkillLifeTap_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(12);
    g.st16(g.arg(0) + 0x18, 0xa);
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate138));
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate137));
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x1a, 0xf);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.ret();
}

// SkillDiseaseTrail::initRamps()  (0x295458)
void SkillDiseaseTrail_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(13);
    g.st16(g.arg(0) + 0x18, 0xa);
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate18));
    g.stf(g.arg(0) + 0x24, 2.0f);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x1a, 0x3);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.ret();
}

// SkillSummonSkeleton::initRamps()  (0x2a9070)
void SkillSummonSkeleton_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(14);
    g.st16(g.arg(0) + 0x18, 0xd);
    g.stf(g.arg(0) + 0x28, 5.0f);
    g.stf(g.arg(0) + 0x24, 1.0f);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x1a, 0x5);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.ret();
}

// SkillRepulseUndead::initRamps()  (0x2ba630)
void SkillRepulseUndead_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(14);
    g.st16(g.arg(0) + 0x18, 0xc8);
    g.stf(g.arg(0) + 0x28, 0.5f);
    g.stf(g.arg(0) + 0x24, 10.0f);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x1a, 0x6);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.ret();
}

// SkillHolyShield::initRamps()  (0x2ae470)
void SkillHolyShield_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(17);
    g.st16(g.arg(0) + 0x18, 0x5);
    g.stf(g.arg(0) + 0x34, g.ldf(kSkillRampRate102));
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate100));
    g.st16(g.arg(0) + 0x1a, 0xa);
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate101));
    g.st16(g.arg(0) + 0x16, 0x1);
    g.st16(g.arg(0) + 0x20, 0x18);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.ret();
}

// SkillHolyStrike::initRamps()  (0x2b2d08)
void SkillHolyStrike_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(18);
    g.st16(g.arg(0) + 0x18, 0x12);
    g.stf(g.arg(0) + 0x2c, 0.25f);
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate113));
    g.st16(g.arg(0) + 0x1a, 0x23);
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate114));
    g.st16(g.arg(0) + 0x12, 0x5);
    g.st16(g.arg(0) + 0x1c, 0x1);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.ret();
}

// SkillHammerOfWrath::initRamps()  (0x2b57c0)
void SkillHammerOfWrath_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(18);
    g.stf(g.arg(0) + 0x2c, 2.5f);
    g.st16(g.arg(0) + 0x18, 0x28);
    g.st16(g.arg(0) + 0x1a, 0xf);
    g.stf(g.arg(0) + 0x28, 2.0f);
    g.st16(g.arg(0) + 0x12, 0x1);
    g.st16(g.arg(0) + 0x1c, 0x5);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.stf(g.arg(0) + 0x24, 2.0f);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.ret();
}

// SkillDismissUndead::initRamps()  (0x2bbc48)
void SkillDismissUndead_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(18);
    g.stf(g.arg(0) + 0x2c, 0.25f);
    g.st16(g.arg(0) + 0x18, 0xfa);
    g.st16(g.arg(0) + 0x1a, 0x32);
    g.stf(g.arg(0) + 0x28, 7.0f);
    g.st16(g.arg(0) + 0x12, 0x1);
    g.st16(g.arg(0) + 0x1c, 0x3);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.stf(g.arg(0) + 0x24, 7.0f);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.ret();
}

// SkillUndeadShield::initRamps()  (0x2b1200)
void SkillUndeadShield_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(19);
    g.st16(g.arg(0) + 0x18, 0x5);
    g.stf(g.arg(0) + 0x2c, 3.0f);
    g.stf(g.arg(0) + 0x24, 5.0f);
    g.st16(g.arg(0) + 0x1a, 0xa);
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate112));
    g.st16(g.arg(0) + 0x12, 0x1);
    g.st16(g.arg(0) + 0x1c, 0x3);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.ret();
}

// SkillClericRoot::initRamps()  (0x2c6188)
void SkillClericRoot_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(19);
    g.st16(g.arg(0) + 0x1a, 0x5);
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate141));
    g.st16(g.arg(0) + 0x1c, 0x32);
    g.stf(g.arg(0) + 0x2c, g.ldf(kSkillRampRate142));
    g.st16(g.arg(0) + 0x16, 0x1);
    g.st16(g.arg(0) + 0x20, 0x37);
    g.st32(g.arg(0) + 0x34, 0);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x18, 0x1);
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate141));
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x12, 0x1);
    g.ret();
}

// SkillEntangle::initRamps()  (0x2c6e00)
void SkillEntangle_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(20);
    g.st16(g.arg(0) + 0x1a, 0x5);
    g.stf(g.arg(0) + 0x34, g.ldf(kSkillRampRate145));
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate143));
    g.st16(g.arg(0) + 0x1c, 0x32);
    g.stf(g.arg(0) + 0x2c, g.ldf(kSkillRampRate144));
    g.st16(g.arg(0) + 0x16, 0x1);
    g.st16(g.arg(0) + 0x20, 0x1e);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x18, 0x1);
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate143));
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x12, 0x1);
    g.ret();
}

// SkillCyclone::initRamps()  (0x29a7c8)
void SkillCyclone_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(21);
    g.st16(g.arg(0) + 0x18, 0x1e);
    g.stf(g.arg(0) + 0x34, g.ldf(kSkillRampRate37));
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate34));
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate35));
    g.st16(g.arg(0) + 0x1c, 0x28);
    g.stf(g.arg(0) + 0x2c, g.ldf(kSkillRampRate36));
    g.st16(g.arg(0) + 0x16, 0x1);
    g.st16(g.arg(0) + 0x20, 0x18);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x1a, 0x1);
    g.st16(g.arg(0) + 0x12, 0x1);
    g.ret();
}

// SkillRiposte::initRamps()  (0x2a5088)
void SkillRiposte_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(21);
    g.st16(g.arg(0) + 0x18, 0x14);
    g.stf(g.arg(0) + 0x24, 4.0f);
    g.st16(g.arg(0) + 0x1a, 0xa);
    g.st16(g.arg(0) + 0x42, 0x2);
    g.stf(g.arg(0) + 0x4c, g.ldf(kSkillRampRate73));
    g.st16(g.arg(0) + 0x3a, 0x1);
    g.st16(g.arg(0) + 0x44, 0xf);
    g.st32(g.arg(0) + 0x50, 0);
    g.st16(g.arg(0) + 0xe, 0);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st32(g.arg(0) + 0x28, 0);
    g.st16(g.arg(0) + 0x38, 0x1);
    g.ret();
}

// SkillBlessed::initRamps()  (0x2a6e18)
void SkillBlessed_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(21);
    g.st16(g.arg(0) + 0x18, 0x5a);
    g.stf(g.arg(0) + 0x34, 1.0f);
    g.stf(g.arg(0) + 0x24, 10.0f);
    g.st16(g.arg(0) + 0x1a, 0x1e);
    g.stf(g.arg(0) + 0x2c, g.ldf(kSkillRampRate78));
    g.st16(g.arg(0) + 0x20, 0x1);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st32(g.arg(0) + 0x28, 0);
    g.st16(g.arg(0) + 0x12, 0x1);
    g.st16(g.arg(0) + 0x1c, 0x1);
    g.st16(g.arg(0) + 0x16, 0x1);
    g.ret();
}

// SkillRoot::initRamps()  (0x2aceb8)
void SkillRoot_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(21);
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate92));
    g.stf(g.arg(0) + 0x34, g.ldf(kSkillRampRate95));
    g.st16(g.arg(0) + 0x1a, 0x5);
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate93));
    g.st16(g.arg(0) + 0x1c, 0x32);
    g.stf(g.arg(0) + 0x2c, g.ldf(kSkillRampRate94));
    g.st16(g.arg(0) + 0x16, 0x1);
    g.st16(g.arg(0) + 0x20, 0x58);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x18, 0x1);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x12, 0x1);
    g.ret();
}

// SkillHealing::initRamps()  (0x2af238)
void SkillHealing_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(21);
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate104));
    g.stf(g.arg(0) + 0x34, g.ldf(kSkillRampRate107));
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate105));
    g.st16(g.arg(0) + 0x12, 0x5);
    g.st16(g.arg(0) + 0x1c, 0xf);
    g.stf(g.arg(0) + 0x2c, g.ldf(kSkillRampRate106));
    g.st16(g.arg(0) + 0x16, 0x1);
    g.st16(g.arg(0) + 0x20, 0x58);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x18, 0xf);
    g.st16(g.arg(0) + 0x10, 0x5);
    g.st16(g.arg(0) + 0x1a, 0x5);
    g.ret();
}

// SkillConeOfFrost::initRamps()  (0x2afcd0)
void SkillConeOfFrost_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(21);
    g.st16(g.arg(0) + 0x18, 0xe1);
    g.stf(g.arg(0) + 0x34, g.ldf(kSkillRampRate111));
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate108));
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate109));
    g.st16(g.arg(0) + 0x1c, 0x14);
    g.stf(g.arg(0) + 0x2c, g.ldf(kSkillRampRate110));
    g.st16(g.arg(0) + 0x16, 0x1);
    g.st16(g.arg(0) + 0x20, 0x24);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x1a, 0x1);
    g.st16(g.arg(0) + 0x12, 0x1);
    g.ret();
}

// SkillDiseaseBolt::initRamps()  (0x293768)
void SkillDiseaseBolt_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(22);
    g.st16(g.arg(0) + 0x18, 0x17);
    g.stf(g.arg(0) + 0x50, g.ldf(kSkillRampRate17));
    g.stf(g.arg(0) + 0x24, 4.0f);
    g.st16(g.arg(0) + 0x10, 0x5);
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate15));
    g.st16(g.arg(0) + 0x42, 0x2);
    g.stf(g.arg(0) + 0x4c, g.ldf(kSkillRampRate16));
    g.st16(g.arg(0) + 0x44, 0x1);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x1a, 0x1);
    g.st16(g.arg(0) + 0x38, 0x1);
    g.st16(g.arg(0) + 0x3a, 0x1);
    g.ret();
}

// SkillConvertEnemy::initRamps()  (0x298aa8)
void SkillConvertEnemy_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(22);
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate28));
    g.stf(g.arg(0) + 0x34, g.ldf(kSkillRampRate30));
    g.st16(g.arg(0) + 0x1a, 0xf);
    g.stf(g.arg(0) + 0x28, 1.0f);
    g.st16(g.arg(0) + 0x1c, 0x28);
    g.stf(g.arg(0) + 0x2c, g.ldf(kSkillRampRate29));
    g.st16(g.arg(0) + 0x16, 0x1);
    g.st16(g.arg(0) + 0x20, 0x61);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x18, 0x1);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x12, 0x1);
    g.ret();
}

// SkillConvertUndead::initRamps()  (0x299500)
void SkillConvertUndead_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(22);
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate31));
    g.stf(g.arg(0) + 0x34, g.ldf(kSkillRampRate33));
    g.st16(g.arg(0) + 0x1a, 0xf);
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate32));
    g.st16(g.arg(0) + 0x1c, 0x28);
    g.stf(g.arg(0) + 0x2c, 2.0f);
    g.st16(g.arg(0) + 0x16, 0x1);
    g.st16(g.arg(0) + 0x20, 0x68);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x18, 0x1);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x12, 0x1);
    g.ret();
}

// SkillFireFlares::initRamps()  (0x2a4888)
void SkillFireFlares_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(22);
    g.st16(g.arg(0) + 0x18, 0x56);
    g.stf(g.arg(0) + 0x30, g.ldf(kSkillRampRate72));
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate69));
    g.st16(g.arg(0) + 0x10, 0x7);
    g.st16(g.arg(0) + 0x1a, 0x20);
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate70));
    g.st16(g.arg(0) + 0x1c, 0x8);
    g.stf(g.arg(0) + 0x2c, g.ldf(kSkillRampRate71));
    g.st16(g.arg(0) + 0x1e, 0x1);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x12, 0x1);
    g.st16(g.arg(0) + 0x14, 0x1);
    g.ret();
}

// SkillCriticalHit::initRamps()  (0x2adba0)
void SkillCriticalHit_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(22);
    g.st16(g.arg(0) + 0x18, 0xa);
    g.stf(g.arg(0) + 0x34, g.ldf(kSkillRampRate99));
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate96));
    g.st16(g.arg(0) + 0x1a, 0x6);
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate97));
    g.st16(g.arg(0) + 0x1c, 0x14);
    g.stf(g.arg(0) + 0x2c, g.ldf(kSkillRampRate98));
    g.st16(g.arg(0) + 0x16, 0x1);
    g.st16(g.arg(0) + 0x20, 0x24);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x12, 0x1);
    g.ret();
}

// SkillWizardBeam::initRamps()  (0x2b9398)
void SkillWizardBeam_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(22);
    g.stf(g.arg(0) + 0x30, g.ldf(kSkillRampRate132));
    g.st16(g.arg(0) + 0x18, 0x26);
    g.stf(g.arg(0) + 0x24, 2.0f);
    g.st16(g.arg(0) + 0x1a, 0x6);
    g.st16(g.arg(0) + 0x1c, 0x1);
    g.stf(g.arg(0) + 0x2c, g.ldf(kSkillRampRate131));
    g.st16(g.arg(0) + 0x14, 0x5);
    g.st16(g.arg(0) + 0x1e, 0x4);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate131));
    g.st16(g.arg(0) + 0x12, 0x5);
    g.ret();
}

// SkillConeOfFire::initRamps()  (0x2b6a10)
void SkillConeOfFire_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(23);
    g.st16(g.arg(0) + 0x18, 0x113);
    g.stf(g.arg(0) + 0x50, g.ldf(kSkillRampRate130));
    g.stf(g.arg(0) + 0x24, 5.0f);
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate129));
    g.st16(g.arg(0) + 0x42, 0x2);
    g.stf(g.arg(0) + 0x4c, 2.0f);
    g.st16(g.arg(0) + 0x3a, 0x1);
    g.st16(g.arg(0) + 0x44, 0x1e);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x1a, 0x1e);
    g.st16(g.arg(0) + 0x38, 0x1);
    g.ret();
}

// SkillRangerCriticalHit::initRamps()  (0x2c7c00)
void SkillRangerCriticalHit_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(24);
    g.st16(g.arg(0) + 0x18, 0xa);
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate146));
    g.st16(g.arg(0) + 0x10, 0x5);
    g.st16(g.arg(0) + 0x1a, 0x2);
    g.stf(g.arg(0) + 0x28, 0.5f);
    g.st16(g.arg(0) + 0x1c, 0xf);
    g.stf(g.arg(0) + 0x2c, 1.0f);
    g.st16(g.arg(0) + 0x16, 0x1);
    g.st16(g.arg(0) + 0x20, 0x24);
    g.st32(g.arg(0) + 0x34, 0);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x12, 0x1);
    g.ret();
}

// SkillDarkness::initRamps()  (0x298180)
void SkillDarkness_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(25);
    g.st16(g.arg(0) + 0x18, 0x32);
    g.stf(g.arg(0) + 0x34, g.ldf(kSkillRampRate27));
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate23));
    g.st16(g.arg(0) + 0x1a, 0x14);
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate24));
    g.stf(g.arg(0) + 0x2c, g.ldf(kSkillRampRate25));
    g.stf(g.arg(0) + 0x30, g.ldf(kSkillRampRate26));
    g.st16(g.arg(0) + 0x16, 0x1);
    g.st16(g.arg(0) + 0x20, 0x21);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x12, 0x1);
    g.st16(g.arg(0) + 0x1c, 0x1);
    g.st16(g.arg(0) + 0x14, 0x1);
    g.st16(g.arg(0) + 0x1e, 0x1);
    g.ret();
}

// SkillHarmTouch::initRamps()  (0x29aed8)
void SkillHarmTouch_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(25);
    g.st16(g.arg(0) + 0x18, 0x1a4);
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate38));
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate39));
    g.st16(g.arg(0) + 0x20, 0xd2);
    g.stf(g.arg(0) + 0x34, g.ldf(kSkillRampRate40));
    g.st16(g.arg(0) + 0x42, 0x5);
    g.stf(g.arg(0) + 0x4c, g.ldf(kSkillRampRate41));
    g.st16(g.arg(0) + 0x3a, 0x1);
    g.st16(g.arg(0) + 0x44, 0x4);
    g.st32(g.arg(0) + 0x50, 0);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x1a, 0x5);
    g.st16(g.arg(0) + 0x16, 0x1);
    g.st16(g.arg(0) + 0x38, 0x1);
    g.ret();
}

// SkillBlindingLight::initRamps()  (0x2ba110)
void SkillBlindingLight_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(25);
    g.st16(g.arg(0) + 0x18, 0x32);
    g.stf(g.arg(0) + 0x30, 0.25f);
    g.stf(g.arg(0) + 0x24, 2.0f);
    g.st16(g.arg(0) + 0x1a, 0x23);
    g.stf(g.arg(0) + 0x28, 3.0f);
    g.st16(g.arg(0) + 0x1c, 0x3);
    g.stf(g.arg(0) + 0x2c, g.ldf(kSkillRampRate133));
    g.st16(g.arg(0) + 0x14, 0x1);
    g.st16(g.arg(0) + 0x1e, 0x2);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x12, 0x1);
    g.ret();
}

// SkillPoisonRain::initRamps()  (0x2bf1c8)
void SkillPoisonRain_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(26);
    g.stf(g.arg(0) + 0x4c, 2.0f);
    g.stf(g.arg(0) + 0x54, g.ldf(kSkillRampRate140));
    g.st16(g.arg(0) + 0x44, 0x2);
    g.stf(g.arg(0) + 0x50, g.ldf(kSkillRampRate139));
    g.st16(g.arg(0) + 0x3c, 0x1);
    g.st16(g.arg(0) + 0x46, 0x3);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x18, 0);
    g.st32(g.arg(0) + 0x24, 0);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x1a, 0);
    g.st32(g.arg(0) + 0x28, 0);
    g.st16(g.arg(0) + 0x12, 0x1);
    g.st16(g.arg(0) + 0x1c, 0);
    g.st32(g.arg(0) + 0x2c, 0);
    g.st16(g.arg(0) + 0x38, 0x1);
    g.st16(g.arg(0) + 0x42, 0x2);
    g.st16(g.arg(0) + 0x3a, 0x1);
    g.ret();
}

// SkillShieldBash::initRamps()  (0x2c89d8)
void SkillShieldBash_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(26);
    g.st16(g.arg(0) + 0x18, 0x1e);
    g.stf(g.arg(0) + 0x34, g.ldf(kSkillRampRate151));
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate147));
    g.st16(g.arg(0) + 0x1a, 0x14);
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate148));
    g.st16(g.arg(0) + 0x1c, 0x4);
    g.stf(g.arg(0) + 0x2c, g.ldf(kSkillRampRate149));
    g.stf(g.arg(0) + 0x30, g.ldf(kSkillRampRate150));
    g.st16(g.arg(0) + 0x16, 0x1);
    g.st16(g.arg(0) + 0x20, 0x1b);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x12, 0x1);
    g.st16(g.arg(0) + 0x14, 0x1);
    g.st16(g.arg(0) + 0x1e, 0x1);
    g.ret();
}

// SkillShock::initRamps()  (0x28d840)
void SkillShock_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(27);
    g.st16(g.arg(0) + 0x18, 0x39);
    g.stf(g.arg(0) + 0x50, g.ldf(kSkillRampRate5));
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate1));
    g.st16(g.arg(0) + 0x10, 0x5);
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate2));
    g.st16(g.arg(0) + 0x20, 0x20);
    g.stf(g.arg(0) + 0x34, g.ldf(kSkillRampRate3));
    g.st16(g.arg(0) + 0x42, 0x2);
    g.stf(g.arg(0) + 0x4c, g.ldf(kSkillRampRate4));
    g.st16(g.arg(0) + 0x3a, 0xa);
    g.st16(g.arg(0) + 0x44, 0x1);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x1a, 0x1);
    g.st16(g.arg(0) + 0x16, 0x1);
    g.st16(g.arg(0) + 0x38, 0x1);
    g.ret();
}

// SkillBash::initRamps()  (0x2a5d58)
void SkillBash_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(27);
    g.st16(g.arg(0) + 0x18, 0x32);
    g.stf(g.arg(0) + 0x34, g.ldf(kSkillRampRate77));
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate74));
    g.st16(g.arg(0) + 0x1a, 0x14);
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate75));
    g.st16(g.arg(0) + 0x1c, 0x4);
    g.stf(g.arg(0) + 0x2c, g.ldf(kSkillRampRate76));
    g.stf(g.arg(0) + 0x30, 0.25f);
    g.st16(g.arg(0) + 0x16, 0x1);
    g.st16(g.arg(0) + 0x20, 0x10);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x12, 0x1);
    g.st16(g.arg(0) + 0x14, 0x1);
    g.st16(g.arg(0) + 0x1e, 0x1);
    g.ret();
}

// SkillAncestralCall::initRamps()  (0x2a8420)
void SkillAncestralCall_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(27);
    g.st16(g.arg(0) + 0x18, 0x7d);
    g.stf(g.arg(0) + 0x34, g.ldf(kSkillRampRate85));
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate81));
    g.st16(g.arg(0) + 0x1a, 0x6e);
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate82));
    g.st16(g.arg(0) + 0x1c, 0x14);
    g.stf(g.arg(0) + 0x2c, g.ldf(kSkillRampRate83));
    g.st16(g.arg(0) + 0x1e, 0x4);
    g.stf(g.arg(0) + 0x30, g.ldf(kSkillRampRate84));
    g.st16(g.arg(0) + 0x16, 0x1);
    g.st16(g.arg(0) + 0x20, 0x55);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x12, 0x1);
    g.st16(g.arg(0) + 0x14, 0x1);
    g.ret();
}

// SkillGroundPound::initRamps()  (0x2908b8)
void SkillGroundPound_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(28);
    g.st16(g.arg(0) + 0x18, 0x46);
    g.stf(g.arg(0) + 0x34, g.ldf(kSkillRampRate9));
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate6));
    g.st16(g.arg(0) + 0x1a, 0x6);
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate7));
    g.stf(g.arg(0) + 0x2c, g.ldf(kSkillRampRate8));
    g.st16(g.arg(0) + 0x14, 0xa);
    g.st16(g.arg(0) + 0x1e, 0x2);
    g.stf(g.arg(0) + 0x30, 0.25f);
    g.st16(g.arg(0) + 0x16, 0x1);
    g.st16(g.arg(0) + 0x20, 0x1c);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x12, 0xa);
    g.st16(g.arg(0) + 0x1c, 0xa);
    g.ret();
}

// SkillCharge::initRamps()  (0x291fc8)
void SkillCharge_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(28);
    g.stf(g.arg(0) + 0x34, g.ldf(kSkillRampRate14));
    g.st16(g.arg(0) + 0x18, 0x78);
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate10));
    g.st16(g.arg(0) + 0x1a, 0x37);
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate11));
    g.st16(g.arg(0) + 0x12, 0xa);
    g.st16(g.arg(0) + 0x1c, 0x3);
    g.stf(g.arg(0) + 0x2c, g.ldf(kSkillRampRate12));
    g.st16(g.arg(0) + 0x14, 0x8);
    g.stf(g.arg(0) + 0x30, g.ldf(kSkillRampRate13));
    g.st16(g.arg(0) + 0x16, 0x1);
    g.st16(g.arg(0) + 0x20, 0x23);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x10, 0xa);
    g.st16(g.arg(0) + 0x1e, 0x1);
    g.ret();
}

// SkillFireStorm::initRamps()  (0x29d1c0)
void SkillFireStorm_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(28);
    g.stf(g.arg(0) + 0x54, g.ldf(kSkillRampRate43));
    g.st16(g.arg(0) + 0x18, 0x4e);
    g.stf(g.arg(0) + 0x24, 5.0f);
    g.stf(g.arg(0) + 0x2c, g.ldf(kSkillRampRate42));
    g.stf(g.arg(0) + 0x4c, 2.0f);
    g.st16(g.arg(0) + 0x3c, 0x1);
    g.st16(g.arg(0) + 0x46, 0x2);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x1a, 0x2);
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate42));
    g.st16(g.arg(0) + 0x12, 0x1);
    g.st16(g.arg(0) + 0x1c, 0x2);
    g.st16(g.arg(0) + 0x38, 0x1);
    g.st16(g.arg(0) + 0x42, 0x2);
    g.st16(g.arg(0) + 0x3a, 0x1);
    g.st16(g.arg(0) + 0x44, 0x2);
    g.stf(g.arg(0) + 0x50, g.ldf(kSkillRampRate43));
    g.ret();
}

// SkillFireArrow::initRamps()  (0x29e2f8)
void SkillFireArrow_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(28);
    g.st16(g.arg(0) + 0x18, 0x1f);
    g.stf(g.arg(0) + 0x4c, 2.0f);
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate44));
    g.st16(g.arg(0) + 0x1a, 0x18b);
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate45));
    g.st16(g.arg(0) + 0x1c, 0x8);
    g.stf(g.arg(0) + 0x2c, g.ldf(kSkillRampRate46));
    g.st16(g.arg(0) + 0x20, 0x19);
    g.stf(g.arg(0) + 0x34, g.ldf(kSkillRampRate47));
    g.st16(g.arg(0) + 0x38, 0x1);
    g.st16(g.arg(0) + 0x42, 0x2);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x12, 0x1);
    g.st16(g.arg(0) + 0x16, 0x1);
    g.ret();
}

// SkillLightningWeapons::initRamps()  (0x2a9d50)
void SkillLightningWeapons_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(28);
    g.stf(g.arg(0) + 0x4c, g.ldf(kSkillRampRate87));
    g.st16(g.arg(0) + 0x1a, 0xf);
    g.stf(g.arg(0) + 0x28, 2.0f);
    g.st16(g.arg(0) + 0x1c, 0x8);
    g.stf(g.arg(0) + 0x2c, 1.0f);
    g.st16(g.arg(0) + 0x14, 0x6);
    g.st16(g.arg(0) + 0x1e, 0x15);
    g.stf(g.arg(0) + 0x30, g.ldf(kSkillRampRate86));
    g.st16(g.arg(0) + 0x38, 0x1);
    g.st16(g.arg(0) + 0x42, 0x2);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x18, 0x6);
    g.stf(g.arg(0) + 0x24, 2.0f);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x12, 0x6);
    g.ret();
}

// SkillFireWeapons::initRamps()  (0x2ab3c0)
void SkillFireWeapons_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(28);
    g.stf(g.arg(0) + 0x4c, g.ldf(kSkillRampRate89));
    g.st16(g.arg(0) + 0x18, 0x15);
    g.stf(g.arg(0) + 0x28, 2.0f);
    g.st16(g.arg(0) + 0x1c, 0x2);
    g.stf(g.arg(0) + 0x2c, g.ldf(kSkillRampRate88));
    g.st16(g.arg(0) + 0x14, 0x6);
    g.st16(g.arg(0) + 0x1e, 0xf);
    g.stf(g.arg(0) + 0x30, 1.0f);
    g.st16(g.arg(0) + 0x38, 0x1);
    g.st16(g.arg(0) + 0x42, 0x4);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.stf(g.arg(0) + 0x24, 2.0f);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x1a, 0xf);
    g.st16(g.arg(0) + 0x12, 0x6);
    g.ret();
}

// SkillDiseaseShield::initRamps()  (0x296790)
void SkillDiseaseShield_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(29);
    g.st16(g.arg(0) + 0x18, 0x14);
    g.stf(g.arg(0) + 0x54, g.ldf(kSkillRampRate22));
    g.st16(g.arg(0) + 0x1a, 0x2);
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate19));
    g.stf(g.arg(0) + 0x2c, g.ldf(kSkillRampRate20));
    g.stf(g.arg(0) + 0x4c, 2.0f);
    g.st16(g.arg(0) + 0x44, 0x5);
    g.stf(g.arg(0) + 0x50, g.ldf(kSkillRampRate21));
    g.st16(g.arg(0) + 0x46, 0x1);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.stf(g.arg(0) + 0x24, 2.0f);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x12, 0x1);
    g.st16(g.arg(0) + 0x1c, 0x5);
    g.st16(g.arg(0) + 0x38, 0x1);
    g.st16(g.arg(0) + 0x42, 0x1);
    g.st16(g.arg(0) + 0x3a, 0x1);
    g.st16(g.arg(0) + 0x3c, 0x1);
    g.ret();
}

// SkillColdWeapons::initRamps()  (0x2ac360)
void SkillColdWeapons_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(29);
    g.stf(g.arg(0) + 0x4c, g.ldf(kSkillRampRate91));
    g.st16(g.arg(0) + 0x18, 0xe);
    g.st16(g.arg(0) + 0x1a, 0xf);
    g.stf(g.arg(0) + 0x28, 2.0f);
    g.st16(g.arg(0) + 0x1c, 0xc);
    g.stf(g.arg(0) + 0x2c, 1.0f);
    g.st16(g.arg(0) + 0x14, 0x6);
    g.st16(g.arg(0) + 0x1e, 0x19);
    g.stf(g.arg(0) + 0x30, g.ldf(kSkillRampRate90));
    g.st16(g.arg(0) + 0x38, 0x1);
    g.st16(g.arg(0) + 0x42, 0x2);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.stf(g.arg(0) + 0x24, 2.0f);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x12, 0x6);
    g.ret();
}

// SkillPoisonArrow::initRamps()  (0x2a0bb0)
void SkillPoisonArrow_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(31);
    g.st16(g.arg(0) + 0x18, 0x28);
    g.stf(g.arg(0) + 0x4c, g.ldf(kSkillRampRate58));
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate53));
    g.st16(g.arg(0) + 0x1a, 0x16e);
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate54));
    g.stf(g.arg(0) + 0x2c, g.ldf(kSkillRampRate55));
    g.st16(g.arg(0) + 0x1e, 0x3);
    g.stf(g.arg(0) + 0x30, g.ldf(kSkillRampRate56));
    g.st16(g.arg(0) + 0x20, 0x25);
    g.stf(g.arg(0) + 0x34, g.ldf(kSkillRampRate57));
    g.st16(g.arg(0) + 0x38, 0x1);
    g.st16(g.arg(0) + 0x42, 0x2);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x12, 0x1);
    g.st16(g.arg(0) + 0x1c, 0x1);
    g.st16(g.arg(0) + 0x14, 0x1);
    g.st16(g.arg(0) + 0x16, 0x1);
    g.ret();
}

// SkillColdArrow::initRamps()  (0x29fb70)
void SkillColdArrow_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(33);
    g.st16(g.arg(0) + 0x18, 0x28);
    g.stf(g.arg(0) + 0x4c, 2.0f);
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate48));
    g.st16(g.arg(0) + 0x1a, 0x1f2);
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate49));
    g.st16(g.arg(0) + 0x1c, 0x6);
    g.stf(g.arg(0) + 0x2c, g.ldf(kSkillRampRate50));
    g.st16(g.arg(0) + 0x1e, 0x3);
    g.stf(g.arg(0) + 0x30, g.ldf(kSkillRampRate51));
    g.st16(g.arg(0) + 0x20, 0xe);
    g.stf(g.arg(0) + 0x34, g.ldf(kSkillRampRate52));
    g.st16(g.arg(0) + 0x38, 0x1);
    g.st16(g.arg(0) + 0x42, 0x2);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x12, 0x1);
    g.st16(g.arg(0) + 0x14, 0x1);
    g.st16(g.arg(0) + 0x16, 0x1);
    g.ret();
}

// SkillShockOfFrost::initRamps()  (0x2be038)
void SkillShockOfFrost_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(35);
    g.st16(g.arg(0) + 0x18, 0x1e);
    g.stf(g.arg(0) + 0x54, 2.0f);
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate134));
    g.stf(g.arg(0) + 0x28, 0.25f);
    g.st16(g.arg(0) + 0x12, 0x5);
    g.st16(g.arg(0) + 0x1c, 0x1b);
    g.stf(g.arg(0) + 0x2c, 4.0f);
    g.st16(g.arg(0) + 0x42, 0x3);
    g.stf(g.arg(0) + 0x4c, g.ldf(kSkillRampRate135));
    g.st16(g.arg(0) + 0x44, 0x1);
    g.stf(g.arg(0) + 0x50, g.ldf(kSkillRampRate136));
    g.st16(g.arg(0) + 0x3c, 0xa);
    g.st16(g.arg(0) + 0x46, 0xe);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x10, 0x5);
    g.st16(g.arg(0) + 0x1a, 0x3);
    g.st16(g.arg(0) + 0x38, 0x1);
    g.st16(g.arg(0) + 0x3a, 0xa);
    g.ret();
}

// SkillMultiFire::initRamps()  (0x2a1be0)
void SkillMultiFire_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(37);
    g.st16(g.arg(0) + 0x18, 0x78);
    g.stf(g.arg(0) + 0x54, g.ldf(kSkillRampRate63));
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate59));
    g.st16(g.arg(0) + 0x1a, 0x1de);
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate60));
    g.stf(g.arg(0) + 0x2c, g.ldf(kSkillRampRate61));
    g.st16(g.arg(0) + 0x20, 0x5);
    g.stf(g.arg(0) + 0x34, g.ldf(kSkillRampRate62));
    g.stf(g.arg(0) + 0x4c, 2.0f);
    g.st16(g.arg(0) + 0x44, 0x1c2);
    g.stf(g.arg(0) + 0x50, 4.0f);
    g.st16(g.arg(0) + 0x3c, 0x1);
    g.st16(g.arg(0) + 0x46, 0x2);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x12, 0x1);
    g.st16(g.arg(0) + 0x1c, 0x2);
    g.st16(g.arg(0) + 0x16, 0x1);
    g.st16(g.arg(0) + 0x38, 0x1);
    g.st16(g.arg(0) + 0x42, 0x2);
    g.st16(g.arg(0) + 0x3a, 0x1);
    g.ret();
}

// SkillExplodeArrow::initRamps()  (0x2a2678)
void SkillExplodeArrow_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(41);
    g.stf(g.arg(0) + 0x54, 1.0f);
    g.st16(g.arg(0) + 0x18, 0x7d);
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate64));
    g.st16(g.arg(0) + 0x1a, 0x1a1);
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate65));
    g.st16(g.arg(0) + 0x12, 0x5);
    g.st16(g.arg(0) + 0x1c, 0x32);
    g.stf(g.arg(0) + 0x2c, g.ldf(kSkillRampRate66));
    g.st16(g.arg(0) + 0x20, 0x44);
    g.stf(g.arg(0) + 0x34, g.ldf(kSkillRampRate67));
    g.st16(g.arg(0) + 0x42, 0x2);
    g.stf(g.arg(0) + 0x4c, 2.0f);
    g.st16(g.arg(0) + 0x44, 0x190);
    g.stf(g.arg(0) + 0x50, 5.0f);
    g.st16(g.arg(0) + 0x3c, 0x1);
    g.st16(g.arg(0) + 0x46, 0x2d);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x16, 0x1);
    g.st16(g.arg(0) + 0x38, 0x1);
    g.st16(g.arg(0) + 0x3a, 0x1);
    g.ret();
}

// SkillFrostStorm::initRamps()  (0x2b3510)
void SkillFrostStorm_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(45);
    g.st16(g.arg(0) + 0x18, 0x14);
    g.stf(g.arg(0) + 0x58, 1.0f);
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate122));
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate123));
    g.stf(g.arg(0) + 0x2c, g.ldf(kSkillRampRate124));
    g.stf(g.arg(0) + 0x30, g.ldf(kSkillRampRate125));
    g.st16(g.arg(0) + 0x20, 0x28);
    g.stf(g.arg(0) + 0x34, g.ldf(kSkillRampRate126));
    g.stf(g.arg(0) + 0x4c, 2.0f);
    g.st16(g.arg(0) + 0x44, 0x2);
    g.stf(g.arg(0) + 0x50, g.ldf(kSkillRampRate127));
    g.st16(g.arg(0) + 0x46, 0x3);
    g.stf(g.arg(0) + 0x54, g.ldf(kSkillRampRate128));
    g.st16(g.arg(0) + 0x3e, 0x1);
    g.st16(g.arg(0) + 0x48, 0x1f);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x10, 0x1);
    g.st16(g.arg(0) + 0x1a, 0x2);
    g.st16(g.arg(0) + 0x12, 0x1);
    g.st16(g.arg(0) + 0x1c, 0x2);
    g.st16(g.arg(0) + 0x14, 0x1);
    g.st16(g.arg(0) + 0x1e, 0x1f);
    g.st16(g.arg(0) + 0x16, 0x1);
    g.st16(g.arg(0) + 0x38, 0x1);
    g.st16(g.arg(0) + 0x42, 0x2);
    g.st16(g.arg(0) + 0x3a, 0x1);
    g.st16(g.arg(0) + 0x3c, 0x1);
    g.ret();
}

// SkillShockOfFire::initRamps()  (0x2b31a0)
void SkillShockOfFire_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(46);
    g.stf(g.arg(0) + 0x58, 1.0f);
    g.st16(g.arg(0) + 0x18, 0xa2);
    g.stf(g.arg(0) + 0x24, g.ldf(kSkillRampRate115));
    g.st16(g.arg(0) + 0x1a, 0x2d);
    g.stf(g.arg(0) + 0x28, g.ldf(kSkillRampRate116));
    g.stf(g.arg(0) + 0x2c, g.ldf(kSkillRampRate117));
    g.stf(g.arg(0) + 0x30, g.ldf(kSkillRampRate118));
    g.st16(g.arg(0) + 0x20, 0x51);
    g.stf(g.arg(0) + 0x34, g.ldf(kSkillRampRate119));
    g.st16(g.arg(0) + 0x42, 0x3);
    g.stf(g.arg(0) + 0x4c, g.ldf(kSkillRampRate120));
    g.st16(g.arg(0) + 0x44, 0x5);
    g.st16(g.arg(0) + 0x3c, 0xa);
    g.st16(g.arg(0) + 0x46, 0x2);
    g.stf(g.arg(0) + 0x54, g.ldf(kSkillRampRate121));
    g.st16(g.arg(0) + 0x3e, 0x1);
    g.st16(g.arg(0) + 0x48, 0xf3);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.st16(g.arg(0) + 0x10, 0x5);
    g.st16(g.arg(0) + 0x12, 0x5);
    g.st16(g.arg(0) + 0x1c, 0x2);
    g.st16(g.arg(0) + 0x14, 0x1);
    g.st16(g.arg(0) + 0x1e, 0xf3);
    g.st16(g.arg(0) + 0x16, 0x1);
    g.st16(g.arg(0) + 0x38, 0x1);
    g.st16(g.arg(0) + 0x3a, 0x5);
    g.stf(g.arg(0) + 0x50, 1.0f);
    g.ret();
}

// The six constant-only initRamps bodies (0x15e9a0-0x15eb5c): no gp rate reads,
// just fixed halfword/float fields. Transcribed in generated store order.

// void SkillDiseaseWeapons::initRamps()  (0x15e9a0)
void SkillDiseaseWeapons_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(8);
    g.st16(g.arg(0) + 0x38, 0x1);
    g.stf(g.arg(0) + 0x4c, 2.0f);
    g.st16(g.arg(0) + 0x42, 0x4); // sh in the jr delay slot
    g.ret();
}

// void SkillPoisonWeapons::initRamps()  (0x15e9f0)
void SkillPoisonWeapons_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(8);
    g.st16(g.arg(0) + 0x38, 0x1);
    g.stf(g.arg(0) + 0x4c, 2.0f);
    g.st16(g.arg(0) + 0x42, 0x2); // sh in the jr delay slot
    g.ret();
}

// void SkillHateBeam::initRamps()  (0x15ea40)
void SkillHateBeam_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(8);
    g.st16(g.arg(0) + 0x38, 0x1);
    g.stf(g.arg(0) + 0x4c, 2.0f);
    g.st16(g.arg(0) + 0x42, 0x2); // sh in the jr delay slot
    g.ret();
}

// void SkillBallOfHate::initRamps()  (0x15ea90)
void SkillBallOfHate_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(8);
    g.st16(g.arg(0) + 0x38, 0x1);
    g.stf(g.arg(0) + 0x4c, 2.0f);
    g.st16(g.arg(0) + 0x42, 0x2); // sh in the jr delay slot
    g.ret();
}

// void SkillDiseaseEffect::initRamps()  (0x15eae0): the only variant with extra fields.
void SkillDiseaseEffect_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(11);
    g.st16(g.arg(0) + 0x42, 0x1);
    g.stf(g.arg(0) + 0x4c, 1.0f);
    g.st16(g.arg(0) + 0x18, 0x3);
    g.st16(g.arg(0) + 0xe, 0x1);
    g.stf(g.arg(0) + 0x24, 1.0f);
    g.st16(g.arg(0) + 0x38, 0x1); // sh in the jr delay slot
    g.ret();
}

// void SkillHateEffect::initRamps()  (0x15eb40)
void SkillHateEffect_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(8);
    g.st16(g.arg(0) + 0x38, 0x1);
    g.stf(g.arg(0) + 0x4c, 2.0f);
    g.st16(g.arg(0) + 0x42, 0x2); // sh in the jr delay slot
    g.ret();
}

// int Skill::evaluateCreatureRampAtRank(int creature, int rank) (0x3135e8): skill value
// for a creature at a rank; 0 when rank is 0 or below the creature's ramp threshold,
// otherwise round-to-nearest of base + scale * (rank - ramp).
void skillEvaluateCreatureRampAtRank(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(39);
    const uint32_t self = g.arg(0);
    const int32_t creature = g.sarg(1), rank = g.sarg(2);
    if (rank == 0) // beqz $a2 -> jr $ra with $v0 = 0 (sll $t0 delay slot writes nothing read)
    {
        g.ret(0);
        return;
    }
    const uint32_t ent2 = self + static_cast<uint32_t>(creature) * 2; // addu $a0,$t0,$a3
    const int32_t ramp = g.lds16(ent2 + 0x38);                        // lh $v1,0x38($a0)
    if (static_cast<int64_t>(rank) < ramp)                            // slt on full-width signed
    {
        g.ret(0);
        return;
    }
    // mtc1/cvt.s.w of the 32-bit subu difference; lh $a0,0x42($v1) is the base.
    const float x = FPU_CVT_S_W(static_cast<int32_t>(
        static_cast<uint32_t>(rank) - static_cast<uint32_t>(ramp)));
    const float base = FPU_CVT_S_W(g.lds16(ent2 + 0x42));
    const float scale = g.ldf(self + static_cast<uint32_t>(creature) * 4 + 0x4C); // lwc1 $f0,0x4C($v0)
    float y = FPU_ADD_S(base, FPU_MUL_S(scale, x)); // mul.s $f0,$f0,$f3; add.s $f1,$f1,$f0
    // c.le.s $f2,$f1 picks +0.5/-0.5 before cvt.w.s. One exit only: g.ret() just
    // sets the guest pc, so a second g.ret() below would overwrite the first result.
    const float z = FPU_C_OLE_S(0.0f, y) ? FPU_ADD_S(y, 0.5f) : FPU_SUB_S(y, 0.5f);
    g.ret(static_cast<uint32_t>(FPU_CVT_W_S(z)));
}

// int playerSetSkillRank(int player, int skill, int rank): finds this player's {skill,rank}
// halfword pair in the static table at 0x408600 + player*0x5DB0 (+0x5CA0). On a match it updates
// the rank in place and returns the pair address; otherwise it appends a new pair before the -1
// terminator and returns its address.
void playerSetSkillRank(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(37);
    SET_GPR_S32(ctx, 2, 0x5db0);                                    // addiu $v0,$zero,0x5DB0: stride
    SET_GPR_S32(ctx, 3, -1);                                       // addiu $v1,$zero,-1: terminator
    const int64_t product = static_cast<int64_t>(GPR_S32(ctx, 4)) * static_cast<int64_t>(GPR_S32(ctx, 2));
    ctx->lo = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(product))); // mult $a0
    ctx->hi = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(product >> 32)));
    SET_GPR_S32(ctx, 4, static_cast<int32_t>(product));            // mflo: a0 = player * stride
    SET_GPR_S32(ctx, 1, 0x00410000);                               // lui $at,0x41
    SET_GPR_S32(ctx, 1, GPR_U32(ctx, 1) - 0x7a00);                 // addiu $at -> 0x408600: table base
    SET_GPR_S32(ctx, 4, GPR_U32(ctx, 1) + GPR_U32(ctx, 4));        // addu $a0,$at,$a0
    SET_GPR_S32(ctx, 2, g.lds16(GPR_U32(ctx, 4) + 0x5ca0));        // lh $v0,0x5CA0($a0): first slot
    if (GPR_U32(ctx, 2) == GPR_U32(ctx, 3))                        // beq $v0,$v1: empty -> append at offset 0
    {
        SET_GPR_S32(ctx, 10, -1);                                  // delay: addiu $t2,-1 (always runs)
        SET_GPR_U64(ctx, 8, 0);                                    // label_1ac338: daddu $t0,$zero,$zero
        SET_GPR_S32(ctx, 2, 0x5ca0);                               // addiu $v0,$t0,0x5CA0 -> append
    }
    else
    {
        SET_GPR_U64(ctx, 9, 0);                                    // daddu $t1,$zero,$zero: byte counter
        SET_GPR_S32(ctx, 7, GPR_U32(ctx, 4) + 0x5ca0);             // addiu $a3,$a0,0x5CA0: cursor
        SET_GPR_S32(ctx, 3, 0x5ca0);                               // addiu $v1,$zero,0x5CA0: pair offset
        SET_GPR_S32(ctx, 2, g.lds16(GPR_U32(ctx, 7)));             // lh $v0,0($a3): first skill
        for (;;) // Search loop at label_1ac2f8.
        {
            SET_GPR_S32(ctx, 7, GPR_S32(ctx, 7) + 4);              // addiu $a3,$a3,4
            const bool match = GPR_U32(ctx, 2) == GPR_U32(ctx, 5); // beq $v0,$a1
            SET_GPR_U64(ctx, 8, GPR_U64(ctx, 3));                  // delay: daddu $t0,$v1,$zero (always)
            if (match)                                             // label_1ac328: update the rank in place
            {
                SET_GPR_S32(ctx, 2, GPR_U32(ctx, 4) + GPR_U32(ctx, 3)); // addu $v0,$a0,$v1
                g.st16(GPR_U32(ctx, 2) + 2, GPR_U32(ctx, 6));          // jr delay: sh $a2,2($v0)
                g.ret();
                return;                                            // jr $ra: C++ must stop here too
            }
            SET_GPR_S32(ctx, 2, g.lds16(GPR_U32(ctx, 7)));          // lh $v0,0($a3): next skill
            SET_GPR_S32(ctx, 9, GPR_S32(ctx, 9) + 4);               // addiu $t1,$t1,4
            SET_GPR_S32(ctx, 3, GPR_S32(ctx, 8) + 4);               // addiu $v1,$t0,4
            const bool notTerm = GPR_U32(ctx, 2) != GPR_U32(ctx, 10); // bne $v0,$t2 (-1)
            SET_GPR_U64(ctx, 8, GPR_U64(ctx, 9));                   // delay: daddu $t0,$t1,$zero (always)
            if (!notTerm)
                break;                                              // terminator reached -> append
            if (g.backedge(0x1ac2f8u, 20))
                return;                                             // checkpoint may yield at the loop head
        }
        SET_GPR_S32(ctx, 2, GPR_U32(ctx, 8) + 0x5ca0);              // b delay: addiu $v0,$t0,0x5CA0
    }
    // label_1ac340: append the {skill,rank} pair at offset $v0 and return its address.
    SET_GPR_S32(ctx, 3, GPR_U32(ctx, 4) + GPR_U32(ctx, 2));         // addu $v1,$a0,$v0
    SET_GPR_U64(ctx, 2, GPR_U64(ctx, 3));                           // daddu $v0,$v1,$zero
    g.st16(GPR_U32(ctx, 2), GPR_U32(ctx, 5));                       // sh $a1,0($v0): skill
    g.st16(GPR_U32(ctx, 3) + 2, GPR_U32(ctx, 6));                   // jr delay: sh $a2,2($v1): rank
    g.ret();                                                        // jr $ra
}

// int playerGetFeatRank(int player, uint64_t featKey): scans up to 64 entries of 56 bytes in the
// player's feat table at 0x422BB8 + [playerBase+0x50]*3592, comparing 64-bit keys. On a match it
// returns the signed rank byte at playerBase+0xF3+i (0 if negative); 0 when not found or player >= 5.
void playerGetFeatRank(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};
    g.charge(37);
    const bool inRange = GPR_U32(ctx, 4) < 5u;      // sltiu $v0,$a0,5 (unsigned)
    SET_GPR_S32(ctx, 3, 0x5db0);                    // bnez delay: addiu $v1,$zero,0x5DB0 (always)
    if (!inRange)
    {
        g.ret(0);                                   // jr $ra; delay daddu $v0,$zero,$zero
        return;                                     // player >= 5: C++ must stop here too
    }
    SET_GPR_U64(ctx, 6, 0);                        // label_1abb60: daddu $a2,$zero,$zero (counter)
    const int64_t product = static_cast<int64_t>(GPR_S32(ctx, 4)) * static_cast<int64_t>(GPR_S32(ctx, 3));
    ctx->lo = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(product))); // mult $v1,$a0,$v1
    ctx->hi = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(product >> 32)));
    SET_GPR_S32(ctx, 3, static_cast<int32_t>(product)); // mflo: v1 = player * 0x5DB0
    SET_GPR_S32(ctx, 1, 0x00410000);               // lui $at,0x41
    SET_GPR_S32(ctx, 1, GPR_U32(ctx, 1) - 0x7a00); // addiu $at -> 0x408600: table base
    SET_GPR_S32(ctx, 3, GPR_U32(ctx, 1) + GPR_U32(ctx, 3)); // addu $v1,$at,$v1: player base
    SET_GPR_S32(ctx, 4, static_cast<int32_t>(g.ld32(GPR_U32(ctx, 3) + 0x50))); // lw $a0,0x50($v1): slot index
    SET_GPR_S32(ctx, 3, GPR_S32(ctx, 3) + 0xf3);   // addiu $v1,$v1,0xF3: rank bytes
    // sll/subu/sll/addu/sll: offset = (((idx*8 - idx) * 64) + idx) * 8 = idx * 3592 (mod 2^32)
    const uint32_t idx = GPR_U32(ctx, 4);
    SET_GPR_S32(ctx, 2, static_cast<int32_t>(((((idx << 3) - idx) << 6) + idx) << 3));
    SET_GPR_S32(ctx, 4, 0x00422bb8);               // lui+addiu $a0 -> 0x422BB8: feat table
    SET_GPR_S32(ctx, 4, GPR_U32(ctx, 4) + GPR_U32(ctx, 2)); // addu $a0,$a0,$v0: this slot's table
    for (;;) // Scan loop at label_1abba0.
    {
        SET_GPR_U64(ctx, 2, READ64(GPR_U32(ctx, 4))); // ld $v0,0($a0): 64-bit feat key
        const bool match = GPR_U64(ctx, 2) == GPR_U64(ctx, 5); // bne $v0,$a1: taken = keep scanning
        SET_GPR_S32(ctx, 4, GPR_S32(ctx, 4) + 0x38);  // bne delay: addiu $a0,$a0,0x38 (always)
        if (match)                                    // bne not taken = found: rank byte sits at $v1
        {
            SET_GPR_S32(ctx, 3, g.lds8(GPR_U32(ctx, 3))); // lb $v1,0($v1): signed rank
            if (GPR_S32(ctx, 3) < 0)                   // bltz: a negative rank reads as 0
            {
                SET_GPR_U64(ctx, 2, 0);                // delay: daddu $v0,$zero,$zero (always)
                g.ret();                              // -> label_1abbd4 jr $ra (no delay slot there)
                return;
            }
            SET_GPR_U64(ctx, 2, GPR_U64(ctx, 3));     // jr delay: daddu $v0,$v1,$zero
            g.ret();                                  // return the rank
            return;
        }
        SET_GPR_S32(ctx, 6, GPR_S32(ctx, 6) + 1);    // label_1abbc0: addiu $a2,$a2,1
        const bool more = GPR_S32(ctx, 6) < 64;      // slti $v0,$a2,0x40
        SET_GPR_S32(ctx, 3, GPR_S32(ctx, 3) + 1);    // bnez delay: addiu $v1,$v1,1 (always)
        if (!more)
            break;                                   // exhausted: 0x1bbd0 sets v0=0, then jr
        if (g.backedge(0x1abba0u, 28))
            return;                                  // checkpoint may yield at the loop head
    }
    SET_GPR_U64(ctx, 2, 0);                         // 0x1bbd0: daddu $v0,$zero,$zero (plain instruction)
    g.ret();                                       // label_1abbd4: jr $ra (no delay slot on this path)
}

// Skill::initRamps(this): 0x313a08-0x313a54. Mechanical conversion of the generated code
// (replay-verified); game-level semantics not independently verified. Entry charge 19; one
// loop pass, head 0x313a28, backedge charge 16 (from 0x313a44 bnez $v0; slti $v0,$a2,5 ->
// 5 iterations). Each pass: sh 0 at +0xe, swc1 $f0 (=0x40000000, 2.0f) at +0x24, sh 1 at
// +0x18, stepping the two pointers by 2 and 4. Returns via jr $ra at 0x313A4C (no delay slot).
void Skill_initRamps(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    Guest g{rdram, ctx, runtime};


    switch (ctx->pc) {
        case 0x313a28u: goto label_313a28;
        default: break;
    }

    g.charge(19);

    // 0x313a08: 0x3c014000  lui         $at, 0x4000
    SET_GPR_S32(ctx, 1, (int32_t)((uint32_t)16384 << 16));
    // 0x313a0c: 0x44810000  mtc1        $at, $f0
    { uint32_t bits = GPR_U32(ctx, 1); std::memcpy(&ctx->f[0], &bits, sizeof(bits)); }
    // 0x313a10: 0x2485000e  addiu       $a1, $a0, 0xE
    SET_GPR_S32(ctx, 5, (int32_t)ADD32(GPR_U32(ctx, 4), 14));
    // 0x313a14: 0x24830024  addiu       $v1, $a0, 0x24
    SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 4), 36));
    // 0x313a18: 0x24840018  addiu       $a0, $a0, 0x18
    SET_GPR_S32(ctx, 4, (int32_t)ADD32(GPR_U32(ctx, 4), 24));
    // 0x313a1c: 0x302d  daddu       $a2, $zero, $zero
    SET_GPR_U64(ctx, 6, (uint64_t)GPR_U64(ctx, 0) + (uint64_t)GPR_U64(ctx, 0));
    // 0x313a20: 0x24070001  addiu       $a3, $zero, 0x1
    SET_GPR_S32(ctx, 7, (int32_t)ADD32(GPR_U32(ctx, 0), 1));
    // 0x313a24: 0x0  nop
    // NOP
label_313a28:
    // 0x313a28: 0x24c60001  addiu       $a2, $a2, 0x1
    SET_GPR_S32(ctx, 6, (int32_t)ADD32(GPR_U32(ctx, 6), 1));
    // 0x313a2c: 0xa4a00000  sh          $zero, 0x0($a1)
    WRITE16(ADD32(GPR_U32(ctx, 5), 0), (uint16_t)GPR_U32(ctx, 0));
    // 0x313a30: 0x28c20005  slti        $v0, $a2, 0x5
    SET_GPR_U64(ctx, 2, ((int64_t)GPR_S64(ctx, 6) < (int64_t)(int32_t)5) ? 1 : 0);
    // 0x313a34: 0xe4600000  swc1        $f0, 0x0($v1)
    g.stf(ADD32(GPR_U32(ctx, 3), 0), ctx->f[0]);
    // 0x313a38: 0xa4870000  sh          $a3, 0x0($a0)
    WRITE16(ADD32(GPR_U32(ctx, 4), 0), (uint16_t)GPR_U32(ctx, 7));
    // 0x313a3c: 0x24840002  addiu       $a0, $a0, 0x2
    SET_GPR_S32(ctx, 4, (int32_t)ADD32(GPR_U32(ctx, 4), 2));
    // 0x313a40: 0x24630004  addiu       $v1, $v1, 0x4
    SET_GPR_S32(ctx, 3, (int32_t)ADD32(GPR_U32(ctx, 3), 4));
    // 0x313a44: 0x1440fff8  bnez        $v0, . + 4 + (-0x8 << 2)
    {
        const bool branch_taken_0x313a44 = (GPR_U64(ctx, 2) != GPR_U64(ctx, 0));
        // 0x313a48: 0x24a50002  addiu       $a1, $a1, 0x2 (Delay Slot)
        SET_GPR_S32(ctx, 5, (int32_t)ADD32(GPR_U32(ctx, 5), 2));
        if (branch_taken_0x313a44) {
            if (g.backedge(0x313A28u, 16u))
                return;
            goto label_313a28;
        }
    }
    // 0x313a4c: 0x3e00008  jr          $ra
    {
        g.ret();     // 0x313a4c: jr $ra
        return;
    }
}

} // namespace

HALOGEN_GAME_FUNC(0x28d810, SkillShock_SkillShock, Void);
HALOGEN_GAME_FUNC(0x290888, SkillGroundPound_SkillGroundPound, Void);
HALOGEN_GAME_FUNC(0x291f98, SkillCharge_SkillCharge, Void);
HALOGEN_GAME_FUNC(0x293738, SkillDiseaseBolt_SkillDiseaseBolt, Void);
HALOGEN_GAME_FUNC(0x295428, SkillDiseaseTrail_SkillDiseaseTrail, Void);
HALOGEN_GAME_FUNC(0x296760, SkillDiseaseShield_SkillDiseaseShield, Void);
HALOGEN_GAME_FUNC(0x298150, SkillDarkness_SkillDarkness, Void);
HALOGEN_GAME_FUNC(0x298a78, SkillConvertEnemy_SkillConvertEnemy, Void);
HALOGEN_GAME_FUNC(0x2994d0, SkillConvertUndead_SkillConvertUndead, Void);
HALOGEN_GAME_FUNC(0x29d190, SkillFireStorm_SkillFireStorm, Void);
HALOGEN_GAME_FUNC(0x2a4858, SkillFireFlares_SkillFireFlares, Void);
HALOGEN_GAME_FUNC(0x2a5d28, SkillBash_SkillBash, Void);
HALOGEN_GAME_FUNC(0x2a6de8, SkillBlessed_SkillBlessed, Void);
HALOGEN_GAME_FUNC(0x2a72c0, SkillMinorHealing_SkillMinorHealing, Void);
HALOGEN_GAME_FUNC(0x2a9040, SkillSummonSkeleton_SkillSummonSkeleton, Void);
HALOGEN_GAME_FUNC(0x2a9d20, SkillLightningWeapons_SkillLightningWeapons, Void);
HALOGEN_GAME_FUNC(0x2ab390, SkillFireWeapons_SkillFireWeapons, Void);
HALOGEN_GAME_FUNC(0x2ac330, SkillColdWeapons_SkillColdWeapons, Void);
HALOGEN_GAME_FUNC(0x2ace88, SkillRoot_SkillRoot, Void);
HALOGEN_GAME_FUNC(0x2adb70, SkillCriticalHit_SkillCriticalHit, Void);
HALOGEN_GAME_FUNC(0x2ae440, SkillHolyShield_SkillHolyShield, Void);
HALOGEN_GAME_FUNC(0x2af208, SkillHealing_SkillHealing, Void);
HALOGEN_GAME_FUNC(0x2b11d0, SkillUndeadShield_SkillUndeadShield, Void);
HALOGEN_GAME_FUNC(0x2b2cd8, SkillHolyStrike_SkillHolyStrike, Void);
HALOGEN_GAME_FUNC(0x2b3170, SkillShockOfFire_SkillShockOfFire, Void);
HALOGEN_GAME_FUNC(0x2b34e0, SkillFrostStorm_SkillFrostStorm, Void);
HALOGEN_GAME_FUNC(0x2b5790, SkillHammerOfWrath_SkillHammerOfWrath, Void);
HALOGEN_GAME_FUNC(0x2ba0e0, SkillBlindingLight_SkillBlindingLight, Void);
HALOGEN_GAME_FUNC(0x2ba600, SkillRepulseUndead_SkillRepulseUndead, Void);
HALOGEN_GAME_FUNC(0x2bbc18, SkillDismissUndead_SkillDismissUndead, Void);
HALOGEN_GAME_FUNC(0x2be008, SkillShockOfFrost_SkillShockOfFrost, Void);
HALOGEN_GAME_FUNC(0x2bf198, SkillPoisonRain_SkillPoisonRain, Void);
HALOGEN_GAME_FUNC(0x2c6158, SkillClericRoot_SkillClericRoot, Void);
HALOGEN_GAME_FUNC(0x2c6dd0, SkillEntangle_SkillEntangle, Void);
HALOGEN_GAME_FUNC(0x2c7bd0, SkillRangerCriticalHit_SkillRangerCriticalHit, Void);
HALOGEN_GAME_FUNC(0x2c89a8, SkillShieldBash_SkillShieldBash, Void);
HALOGEN_GAME_FUNC(0x29a710, SkillCyclone_SkillCyclone, Void);
HALOGEN_GAME_FUNC(0x29aea8, SkillHarmTouch_SkillHarmTouch, Void);
HALOGEN_GAME_FUNC(0x29e2c8, SkillFireArrow_SkillFireArrow, Void);
HALOGEN_GAME_FUNC(0x29fb40, SkillColdArrow_SkillColdArrow, Void);
HALOGEN_GAME_FUNC(0x2a0b80, SkillPoisonArrow_SkillPoisonArrow, Void);
HALOGEN_GAME_FUNC(0x2a1bb0, SkillMultiFire_SkillMultiFire, Void);
HALOGEN_GAME_FUNC(0x2a2648, SkillExplodeArrow_SkillExplodeArrow, Void);
HALOGEN_GAME_FUNC(0x2a2b38, SkillArchery_SkillArchery, Void);
HALOGEN_GAME_FUNC(0x2a2b68, SkillArchery_initRamps, Void);
HALOGEN_GAME_FUNC(0x2a5058, SkillRiposte_SkillRiposte, Void);
HALOGEN_GAME_FUNC(0x2a72f0, SkillMinorHealing_initRamps, Void);
HALOGEN_GAME_FUNC(0x2a83f0, SkillAncestralCall_SkillAncestralCall, Void);
HALOGEN_GAME_FUNC(0x2ae6b8, SkillDodge_SkillDodge, Void);
HALOGEN_GAME_FUNC(0x2ae6e8, SkillDodge_initRamps, Void);
HALOGEN_GAME_FUNC(0x2afca0, SkillConeOfFrost_SkillConeOfFrost, Void);
HALOGEN_GAME_FUNC(0x2b69e0, SkillConeOfFire_SkillConeOfFire, Void);
HALOGEN_GAME_FUNC(0x2b6b58, SkillRegeneration_SkillRegeneration, Void);
HALOGEN_GAME_FUNC(0x2b9368, SkillWizardBeam_SkillWizardBeam, Void);
HALOGEN_GAME_FUNC(0x2be1b8, SkillLifeTap_SkillLifeTap, Void);
HALOGEN_GAME_FUNC(0x2be1e8, SkillLifeTap_initRamps, Void);
HALOGEN_GAME_FUNC(0x295458, SkillDiseaseTrail_initRamps, Void);
HALOGEN_GAME_FUNC(0x2a9070, SkillSummonSkeleton_initRamps, Void);
HALOGEN_GAME_FUNC(0x2ba630, SkillRepulseUndead_initRamps, Void);
HALOGEN_GAME_FUNC(0x2ae470, SkillHolyShield_initRamps, Void);
HALOGEN_GAME_FUNC(0x2b2d08, SkillHolyStrike_initRamps, Void);
HALOGEN_GAME_FUNC(0x2b57c0, SkillHammerOfWrath_initRamps, Void);
HALOGEN_GAME_FUNC(0x2bbc48, SkillDismissUndead_initRamps, Void);
HALOGEN_GAME_FUNC(0x2b1200, SkillUndeadShield_initRamps, Void);
HALOGEN_GAME_FUNC(0x2c6188, SkillClericRoot_initRamps, Void);
HALOGEN_GAME_FUNC(0x2c6e00, SkillEntangle_initRamps, Void);
HALOGEN_GAME_FUNC(0x29a7c8, SkillCyclone_initRamps, Void);
HALOGEN_GAME_FUNC(0x2a5088, SkillRiposte_initRamps, Void);
HALOGEN_GAME_FUNC(0x2a6e18, SkillBlessed_initRamps, Void);
HALOGEN_GAME_FUNC(0x2aceb8, SkillRoot_initRamps, Void);
HALOGEN_GAME_FUNC(0x2af238, SkillHealing_initRamps, Void);
HALOGEN_GAME_FUNC(0x2afcd0, SkillConeOfFrost_initRamps, Void);
HALOGEN_GAME_FUNC(0x293768, SkillDiseaseBolt_initRamps, Void);
HALOGEN_GAME_FUNC(0x298aa8, SkillConvertEnemy_initRamps, Void);
HALOGEN_GAME_FUNC(0x299500, SkillConvertUndead_initRamps, Void);
HALOGEN_GAME_FUNC(0x2a4888, SkillFireFlares_initRamps, Void);
HALOGEN_GAME_FUNC(0x2adba0, SkillCriticalHit_initRamps, Void);
HALOGEN_GAME_FUNC(0x2b9398, SkillWizardBeam_initRamps, Void);
HALOGEN_GAME_FUNC(0x2b6a10, SkillConeOfFire_initRamps, Void);
HALOGEN_GAME_FUNC(0x2c7c00, SkillRangerCriticalHit_initRamps, Void);
HALOGEN_GAME_FUNC(0x298180, SkillDarkness_initRamps, Void);
HALOGEN_GAME_FUNC(0x29aed8, SkillHarmTouch_initRamps, Void);
HALOGEN_GAME_FUNC(0x2ba110, SkillBlindingLight_initRamps, Void);
HALOGEN_GAME_FUNC(0x2bf1c8, SkillPoisonRain_initRamps, Void);
HALOGEN_GAME_FUNC(0x2c89d8, SkillShieldBash_initRamps, Void);
HALOGEN_GAME_FUNC(0x28d840, SkillShock_initRamps, Void);
HALOGEN_GAME_FUNC(0x2a5d58, SkillBash_initRamps, Void);
HALOGEN_GAME_FUNC(0x2a8420, SkillAncestralCall_initRamps, Void);
HALOGEN_GAME_FUNC(0x2908b8, SkillGroundPound_initRamps, Void);
HALOGEN_GAME_FUNC(0x291fc8, SkillCharge_initRamps, Void);
HALOGEN_GAME_FUNC(0x29d1c0, SkillFireStorm_initRamps, Void);
HALOGEN_GAME_FUNC(0x29e2f8, SkillFireArrow_initRamps, Void);
HALOGEN_GAME_FUNC(0x2a9d50, SkillLightningWeapons_initRamps, Void);
HALOGEN_GAME_FUNC(0x2ab3c0, SkillFireWeapons_initRamps, Void);
HALOGEN_GAME_FUNC(0x296790, SkillDiseaseShield_initRamps, Void);
HALOGEN_GAME_FUNC(0x2ac360, SkillColdWeapons_initRamps, Void);
HALOGEN_GAME_FUNC(0x2a0bb0, SkillPoisonArrow_initRamps, Void);
HALOGEN_GAME_FUNC(0x29fb70, SkillColdArrow_initRamps, Void);
HALOGEN_GAME_FUNC(0x2be038, SkillShockOfFrost_initRamps, Void);
HALOGEN_GAME_FUNC(0x2a1be0, SkillMultiFire_initRamps, Void);
HALOGEN_GAME_FUNC(0x2a2678, SkillExplodeArrow_initRamps, Void);
HALOGEN_GAME_FUNC(0x2b3510, SkillFrostStorm_initRamps, Void);
HALOGEN_GAME_FUNC(0x2b31a0, SkillShockOfFire_initRamps, Void);
HALOGEN_GAME_FUNC(0x15e9a0, SkillDiseaseWeapons_initRamps, Void);
HALOGEN_GAME_FUNC(0x15e9f0, SkillPoisonWeapons_initRamps, Void);
HALOGEN_GAME_FUNC(0x15ea40, SkillHateBeam_initRamps, Void);
HALOGEN_GAME_FUNC(0x15ea90, SkillBallOfHate_initRamps, Void);
HALOGEN_GAME_FUNC(0x15eae0, SkillDiseaseEffect_initRamps, Void);
HALOGEN_GAME_FUNC(0x15eb40, SkillHateEffect_initRamps, Void);
HALOGEN_GAME_FUNC(0x3135e8, skillEvaluateCreatureRampAtRank, Int);
HALOGEN_GAME_FUNC(0x1ac2c0, playerSetSkillRank, Int);
HALOGEN_GAME_FUNC(0x1abb48, playerGetFeatRank, Int);
HALOGEN_GAME_FUNC(0x313a08, Skill_initRamps, Void);
