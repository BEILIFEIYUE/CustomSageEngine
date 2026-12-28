/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// SageBinaryBinder.cpp -- see SageBinaryBinder.h.

#include "PreRTS.h"

#include "Common/SageBinaryBinder.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/ModelState.h"
#include "Common/NameKeyGenerator.h"
#include "Common/SageAssetManager.h"
#include "Common/SageEnums.h"
#include "Common/SageCC3Modules.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"
#include "Common/SageXmlView.h"
#include "Common/Science.h"
#include "Common/SpecialPower.h"
#include "Common/ThingFactory.h"
#include "Common/ThingSort.h"
#include "Common/ThingTemplate.h"
#include "Common/ModuleFactory.h"
#include "Common/ProductionPrerequisite.h"
#include "Common/Radar.h"
#include "Common/Upgrade.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Eva.h"
#include "GameClient/FXList.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameClient/GameText.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/Module/RA3AnimationSoundClientBehavior.h"
#include "GameClient/Module/RA3EvaAnnounceClientCreate.h"
#include "GameClient/Module/RA3EvaAnnounceSpecialPowerReadyClientUpdate.h"
#include "GameClient/Module/RA3LargeGroupAudioClientUpdate.h"
#include "GameClient/Module/RA3ModelConditionAudioLoopClientBehavior.h"
#include "GameClient/Module/RA3ModelConditionEvaEventSelectorClientBehavior.h"
#include "GameClient/Module/RA3ModelConditionSoundSelectorClientBehavior.h"
#include "GameClient/Module/RA3SoundSelectorClientUpdate.h"
#include "GameClient/Module/RA3UpgradeSoundSelectorClientBehavior.h"
#include "GameLogic/Armor.h"
#include "GameLogic/ArmorSet.h"
#include "GameLogic/RA3ArmorTemplate.h"
#include "GameLogic/RA3ArmorTemplateSet.h"
#include "GameLogic/RA3GameDependency.h"
#include "GameLogic/RA3PlayerTech.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/RA3UpgradeTemplate.h"
#include "GameLogic/Damage.h"
#include "GameLogic/FPUControl.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/RA3LocomotorSet.h"
#include "GameLogic/RA3LocomotorTemplate.h"
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponEffect.h"
#include "GameLogic/WeaponSet.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3JetAIUpdate.h"
#include "GameLogic/RA3TurretAI.h"
#include "GameLogic/Module/ActiveBody.h"
#include "GameLogic/Module/RA3ActiveBody.h"
#include "GameLogic/Module/RA3PropBody.h"
#include "GameLogic/Module/ArmorUpgrade.h"
#include "GameLogic/Module/AutoDepositUpdate.h"
#include "GameLogic/Module/AutoHealBehavior.h"
#include "GameLogic/Module/RA3CaptureBehavior.h"
#include "GameLogic/Module/CC3CaptureBehavior.h"
#include "GameLogic/Module/RA3SpecialPowerDispatchSpecialPower.h"
#include "GameLogic/Module/RA3HordeDispatchSpecialPower.h"
#include "GameLogic/Module/RA3MoveToPositionAndEvacuateSpecialPower.h"
#include "GameLogic/Module/RA3CreateAndEnterObjectSpecialPower.h"
#include "GameLogic/Module/CC3SpecialPowerDispatchSpecialPower.h"
#include "GameLogic/Module/RA3UnpauseSpecialPowerUpgrade.h"
#include "GameLogic/Module/CC3UnpauseSpecialPowerUpgrade.h"
#include "GameLogic/Module/RA3TransportHelicopterAIUpdate.h"
#include "GameLogic/Module/RA3SupplyTruckAIUpdate.h"
#include "GameLogic/Module/RA3DeployStyleAIUpdate.h"
#include "GameLogic/Module/CC3SupplyCenterDockUpdate.h"
#include "GameLogic/Module/RA3FindCoverBehavior.h"
#include "GameLogic/Module/CC3FindCoverBehavior.h"
#include "GameLogic/Module/CC3HordeContain.h"
#include "GameLogic/Module/CC3HordeAIUpdate.h"
#include "GameLogic/Module/RA3GrantUpgradeAreaSpecialPower.h"
#include "GameLogic/Module/RA3ReplaceSelfUpgrade.h"
#include "GameLogic/Module/RA3UpgradeGrantModules.h"
#include "GameLogic/Module/RA3CloneStoredObjectsSpecialPower.h"
#include "GameLogic/Module/RA3RadarJamSpecialPower.h"
#include "GameLogic/Module/RA3RadarScanMapSpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3RadarHackSpecialPower.h"
#include "GameLogic/Module/RA3MinefieldBehavior.h"
#include "GameLogic/Module/RA3StructurePlacementBehavior.h"
#include "GameLogic/Module/RA3FreefallUpdate.h"
#include "GameLogic/Module/RA3HeightDieUpdate.h"
#include "GameLogic/Module/RA3ReplaceDrawModuleBehavior.h"
#include "GameLogic/Module/RA3SwitchLocomotorUpdate.h"
#include "GameLogic/Module/RA3TimedOpacityUpdate.h"
#include "GameLogic/Module/RA3PlayerUpgradeSpecialPower.h"
#include "GameLogic/Module/RA3GiveProductionBonusSpecialPower.h"
#include "GameLogic/Module/RA3DynamicsUpdate.h"
#include "GameLogic/Module/RA3PlayerPowerManagerBehavior.h"
#include "GameLogic/Module/RA3LUAEventListBehavior.h"
#include "GameLogic/Module/RA3BuildingBehavior.h"
#include "GameLogic/Module/CC3BuildingBehavior.h"
#include "GameLogic/Module/RA3TrackDamage.h"
#include "GameLogic/Module/RA3InvisibilityBehaviorModule.h"
#include "GameLogic/Module/RA3SpecialPowerAssistResponseBehavior.h"
#include "GameLogic/Module/RA3CaptureSpecialAbilityUpdate.h"
#include "GameLogic/Module/CC3CaptureSpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3OCLMonitorSpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3ReturnToDockSpecialPower.h"
#include "GameLogic/Module/CC3ReturnToDockSpecialPower.h"
#include "GameLogic/Module/CC3CombineSpecialPowerModule.h"
#include "GameLogic/Module/CC3HordeGarrisonContain.h"
#include "GameLogic/Module/CC3HordeTransportContain.h"
#include "GameLogic/Module/RA3ShieldBody.h"
#include "GameLogic/Module/CC3ShieldBody.h"
#include "GameLogic/Module/CC3SuppressionUpdate.h"
#include "GameLogic/Module/CC3StoreObjectsSpecialPower.h"
#include "GameLogic/Module/RA3TeleportToCasterSpecialPower.h"
#include "GameLogic/Module/CC3TeleportToCasterSpecialPower.h"
#include "GameLogic/Module/RA3TemporaryOwnerSpecialPower.h"
#include "GameLogic/Module/RA3DistributedMoney.h"
#include "GameLogic/Module/CC3DistributedMoney.h"
#include "GameLogic/Module/RA3TiberiumCrystalBehavior.h"
#include "GameLogic/Module/RA3TiberiumFieldBehavior.h"
#include "GameLogic/Module/CC3TunnelContain.h"
#include "GameLogic/Module/CC3StructureCollapseUpdate.h"
#include "GameLogic/Module/CC3GettingBuiltBehavior.h"
#include "GameLogic/Module/CC3RebuildHoleBehavior.h"
#include "GameLogic/Module/CC3ShroudCrateCollide.h"
#include "GameLogic/Module/CC3BannerCarrierUpgrade.h"
#include "GameLogic/Module/CC3FlammableUpdate.h"
#include "GameLogic/Module/CC3TiberiumThiefSpecialAbilityUpdate.h"
#include "GameLogic/Module/CC3AISpecialPowerUpdate.h"
#include "GameLogic/Module/RA3CompositeStructureInfoModule.h"
#include "GameLogic/Module/RA3GatherSlavesUpdate.h"
#include "GameLogic/Module/RA3InitiateRepairDie.h"
#include "GameLogic/Module/RA3KeepObjectDie.h"
#include "GameLogic/Module/RA3WallHubBehavior.h"
#include "GameLogic/Module/RA3CombinedInfoModule.h"
#include "GameLogic/Module/RA3DamageStateList.h"
#include "GameLogic/Module/RA3PowerUpdate.h"
#include "GameLogic/Module/RA3HealContain.h"
#include "GameLogic/Module/RA3TunnelTeleportContain.h"
#include "GameLogic/Module/RA3TiberiumGrowthModBehavior.h"
#include "GameLogic/Module/CommandSetUpgrade.h"
#include "GameLogic/Module/CrateCollide.h"
#include "GameLogic/Module/CreateObjectDie.h"
#include "GameLogic/Module/DumbProjectileBehavior.h"
#include "GameLogic/Module/FXListDie.h"
#include "GameLogic/Module/FireWeaponWhenDeadBehavior.h"
#include "GameLogic/Module/GarrisonContain.h"
#include "GameLogic/Module/HealCrateCollide.h"
#include "GameLogic/Module/JetAIUpdate.h"
#include "GameLogic/Module/LifetimeUpdate.h"
#include "GameLogic/Module/MinefieldBehavior.h"
#include "GameLogic/Module/ModelConditionUpgrade.h"
#include "GameLogic/Module/MoneyCrateCollide.h"
#include "GameLogic/Module/OCLSpecialPower.h"
#include "GameLogic/Module/ObjectCreationUpgrade.h"
#include "GameLogic/Module/OpenContain.h"
#include "GameLogic/Module/ParkingPlaceBehavior.h"
#include "GameLogic/Module/ZHPhysicsBehavior.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3ProjectileUpdate.h"
#include "GameLogic/Module/PowerPlantUpgrade.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/QueueProductionExitUpdate.h"
#include "GameLogic/Module/RA3AnimalAIUpdate.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3MoneyGainAttachUpdate.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3AddToLiftSpecialPower.h"
#include "GameLogic/Module/RA3FlingStoredSpecialPower.h"
#include "GameLogic/Module/RA3LureObjectsUpdate.h"
#include "GameLogic/Module/RA3AddToLureSpecialPower.h"
#include "GameLogic/Module/RA3ReactionFXOnDamage.h"
#include "GameLogic/Module/RA3GateOpenAndCloseBehavior.h"
#include "GameLogic/Module/RA3EnableDynamicsCollide.h"
#include "GameLogic/Module/RA3DamageDynamicsCollide.h"
#include "GameLogic/Module/RA3AudioDynamicsCollide.h"
#include "GameLogic/Module/RA3AttributeCrateCollide.h"
#include "GameLogic/Module/RA3SpawnCrateUpdate.h"
#include "GameLogic/Module/RA3DistributeEnergyBehavior.h"
#include "GameLogic/Module/RA3SelectiveVisibilityBehavior.h"
#include "GameLogic/Module/RA3UnitVisionBehavior.h"
#include "GameLogic/Module/RA3AudioLoopUpgrade.h"
#include "GameLogic/Module/RA3ActivatePowerOnCreate.h"
#include "GameLogic/Module/RA3BridgeBuilderBehavior.h"
#include "GameLogic/Module/RA3StoreObjectsSpecialPower.h"
#include "GameLogic/Module/RA3TeleportStoredObjectsSpecialPower.h"
#include "GameLogic/Module/RA3TeleportStoredObjectsUpdate.h"
#include "GameLogic/Module/CC3ConstructionQueue.h"
#include "GameLogic/Module/RA3OpenContain.h"
#include "GameLogic/Module/RA3TransportContain.h"
#include "GameLogic/Module/RA3GarrisonContain.h"
#include "GameLogic/Module/RA3ContestableGarrisonContain.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/RA3ProductionUpdate.h"
#include "GameLogic/Module/RA3QueueProductionExitUpdate.h"
#include "GameLogic/Module/RA3ParkingPlaceBehavior.h"
#include "GameLogic/Module/RA3SpawnBehavior.h"
#include "GameLogic/Module/RA3StructureUnpackUpdate.h"
#include "GameLogic/Module/RA3UnitUnpackUpdate.h"
#include "GameLogic/Module/RA3StructureSellUpdate.h"
#include "GameLogic/Module/RA3RepairUpdate.h"
#include "GameLogic/Module/RA3WallPiece.h"
#include "GameLogic/Module/RA3BuildingDestruction.h"
#include "GameLogic/Module/RA3AssistedPlacementBehavior.h"
#include "GameLogic/Module/RA3AssistedPlacementInfoBehavior.h"
#include "GameLogic/Module/RA3OreMinerBehavior.h"
#include "GameLogic/Module/RA3OreNodeBehavior.h"
#include "GameLogic/Module/RA3QueueDockBehavior.h"
#include "GameLogic/Module/RA3SpecialDisguiseUpdate.h"
#include "GameLogic/Module/RA3DieOnProducerDeath.h"
#include "GameLogic/Module/RA3SlavedUpdate.h"
#include "GameLogic/Module/RA3SpawnedSlaveUpdate.h"
#include "GameLogic/Module/RA3SlaveWatcher.h"
#include "GameLogic/Module/RA3PassiveAreaEffect.h"
#include "GameLogic/Module/RA3EjectPassengersUpdate.h"
#include "GameLogic/Module/RA3EngineerContain.h"
#include "GameLogic/Module/RA3InfiltratorContain.h"
#include "GameLogic/Module/RA3SlaughterHordeContain.h"
#include "GameLogic/Module/RA3FireWeaponCollide.h"
#include "GameLogic/Module/RA3FireWeaponUpdate.h"
#include "GameLogic/Module/RA3GrapplingHookUpdate.h"
#include "GameLogic/Module/RA3CaptureAndGiveUpgrade.h"
#include "GameLogic/Module/RA3InvisibilityBroadcastUpdate.h"
#include "GameLogic/Module/RA3SecondaryObjectListenerModule.h"
#include "GameLogic/Module/RA3LiftObjectUpdate.h"
#include "GameLogic/Module/RA3LoseHealthUpdate.h"
#include "GameLogic/Module/RA3MagneticEffectUpdate.h"
#include "GameLogic/Module/RA3MonitorConditionUpdate.h"
#include "GameLogic/Module/RA3MovementSpecialPower.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/RA3ActivateModuleSpecialPower.h"
#include "GameLogic/Module/RA3ReturnToProducerSpecialPower.h"
#include "GameLogic/Module/RA3RecallUnitsSpecialPower.h"
#include "GameLogic/Module/RA3OCLSpecialPower.h"
#include "GameLogic/RA3OCL/RA3ObjectCreationList.h"
#include "GameLogic/Module/RA3BombardAreaUpdate.h"
#include "GameLogic/Module/RA3SuckUpObjectsUpdate.h"
#include "GameLogic/Module/RA3SqueezeFlingUpdate.h"
#include "GameLogic/Module/RA3DestroyObjectsUpdate.h"
#include "GameLogic/Module/RA3StrafeAreaUpdate.h"
#include "GameLogic/Module/RA3StrafeChooser.h"
#include "GameLogic/Module/RA3LineSegmentDamageUpdate.h"
#include "GameLogic/Module/RA3PrematureDischargeSpecialPower.h"
#include "GameLogic/Module/RA3WeaponScatterEffectUpdate.h"
#include "GameLogic/Module/RA3LaserScatterUpdate.h"
#include "GameLogic/Module/RA3SecondaryDamageTracker.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"
#include "GameLogic/Module/RA3ShieldSphereUpdate.h"
#include "GameLogic/Module/RA3YurikoShieldSphereUpdate.h"
#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3WeaponFireSpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3ReplaceSelfSpecialAbility.h"
#include "GameLogic/Module/RA3ProjectileReplaceSelfSpecialAbility.h"
#include "GameLogic/Module/RA3AssembleStructureSpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3DominateEnemySpecialPower.h"
#include "GameLogic/Module/RA3BeamSpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3ChargeWeaponUpdate.h"
#include "GameLogic/Module/RA3InvalidTargetsDeathUpdate.h"
#include "GameLogic/Module/RA3OCLMonitorUpdate.h"
#include "GameLogic/Module/RA3HitReactionBehavior.h"
#include "GameLogic/Module/RA3AimWeaponBehavior.h"
#include "GameLogic/Module/RA3EmotionTrackerUpdate.h"
#include "GameLogic/Module/RA3AttackAssistResponseBehavior.h"
#include "GameLogic/Module/RA3NotifyWhenAttackingBehavior.h"
#include "GameLogic/Module/RA3SpiderHoleUpdate.h"
#include "GameLogic/Module/RA3StancesBehavior.h"
#include "GameLogic/Module/RA3RunOffMapBehavior.h"
#include "GameLogic/Module/RA3SetLocomotorSpeedUpdate.h"
#include "GameLogic/Module/RA3AttributeModifierAuraUpdate.h"
#include "GameLogic/Module/RA3GatherEjectUpdate.h"
#include "GameLogic/Module/RA3EncloseUpdate.h"
#include "GameLogic/Module/RA3MonitorSpecialPowerTimerUpdate.h"
#include "GameLogic/Module/RA3CircularDamageUpdate.h"
#include "GameLogic/Module/RA3ConvergingLaserStateModule.h"
#include "GameLogic/Module/RA3DamageSphereUpdate.h"
#include "GameLogic/Module/RA3LaserStateModule.h"
#include "GameLogic/Module/RA3LinearDamageUpdate.h"
#include "GameLogic/Module/RA3StreamStateModule.h"
#include "GameLogic/Module/RA3SweepingLaserStateModule.h"
#include "GameLogic/Module/RA3StoreCurrentStateUpdate.h"
#include "GameLogic/Module/RA3ReconstituteStateSpecialAbility.h"
#include "GameLogic/Module/RA3ToggleAbilityUpdate.h"
#include "GameLogic/Module/RA3LevelUpUpgrade.h"
#include "GameLogic/Module/RA3AttributeModifierUpgrade.h"
#include "GameLogic/Module/RA3StatusBitsUpgrade.h"
#include "GameLogic/Module/RA3WeaponSetUpdate.h"
#include "GameLogic/Module/RA3CrateCollide.h"
#include "GameLogic/Module/RA3RandomCrateCollide.h"
#include "GameLogic/Module/RA3SubObjectsUpgrade.h"
#include "GameLogic/Module/RA3ModelConditionUpgrade.h"
#include "GameLogic/Module/RA3FXListBehavior.h"
#include "GameLogic/Module/RA3SquishCollide.h"
#include "GameLogic/Module/RA3TechUpgrade.h"
#include "GameLogic/Module/RA3TechUpgradeReceiver.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/RA3DieModule.h"
#include "GameLogic/Module/RA3DestroyDie.h"
#include "GameLogic/Module/RA3CrushDie.h"
#include "GameLogic/Module/RA3CreateObjectDie.h"
#include "GameLogic/Module/RA3FireWeaponWhenDeadBehavior.h"
#include "GameLogic/Module/RA3SlowDeathBehavior.h"
#include "GameLogic/Module/RA3ShipSlowDeathBehavior.h"
#include "GameLogic/Module/RA3TemporarilyDefectUpdate.h"
#include "GameLogic/Module/CC3SpawnHordeMemberSpecialPower.h"
#include "GameLogic/Module/CC3SalvagerInfo.h"
#include "GameLogic/Module/CC3TiberiumFieldModBehavior.h"
#include "GameLogic/Module/CC3FloodUpdate.h"
#include "GameLogic/Module/CC3HordeDispatchSpecialPowerModule.h"
#include "GameLogic/Module/RA3DeployStyleAIUpdate.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/Module/RA3AutoHealBehavior.h"
#include "GameLogic/Module/RA3LifetimeUpdate.h"
#include "GameLogic/Module/RA3ToppleUpdate.h"
#include "GameLogic/Module/RA3StealthDetectorUpdate.h"
#include "GameLogic/Module/CC3StealthDetectorUpdate.h"
#include "GameLogic/Module/RA3InvisibilityUpdate.h"
#include "GameLogic/Module/CC3InvisibilityUpdate.h"
#include "GameLogic/Module/RA3AutoDepositUpdate.h"
#include "GameLogic/Module/RA3SuppressionUpdate.h"
#include "GameLogic/Module/RA3UpgradeModule.h"
#include "GameLogic/Module/RA3CommandSetUpgrade.h"
#include "GameLogic/Module/RA3ObjectCreationUpgrade.h"
#include "GameLogic/Module/RA3ArmorUpgrade.h"
#include "GameLogic/Module/RA3PowerUpgrade.h"
#include "GameLogic/Module/RA3HealCrateCollide.h"
#include "GameLogic/Module/RA3MoneyCrateCollide.h"
#include "GameLogic/Module/RA3VeterancyCrateCollide.h"
#include "GameLogic/Module/RA3UnitCrateCollide.h"
#include "GameLogic/Module/RA3SalvageCrateCollide.h"
#include "GameLogic/Module/RA3ClusterBombUpdate.h"
#include "GameLogic/Module/RA3RandomModelCondition.h"
#include "GameLogic/Module/RA3WanderAIUpdate.h"
#include "GameLogic/Module/RA3LocomotorSetUpgrade.h"
#include "GameLogic/Module/RA3StorePurchasedUpgradeBehavior.h"
#include "GameLogic/Module/RA3RestrictSpecialPowerBehavior.h"
#include "GameLogic/Module/RA3HelicopterSlowDeathBehavior.h"
#include "GameLogic/Module/RA3SwitchLocomotorsSpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3BeamTargetBehavior.h"
#include "GameLogic/Module/CC3LargeGroupAudioUpdate.h"
#include "GameLogic/Module/SalvageCrateCollide.h"
#include "GameLogic/Module/ShroudCrateCollide.h"
#include "GameLogic/Module/SlowDeathBehavior.h"
#include "GameLogic/Module/SpawnBehavior.h"
#include "GameLogic/Module/SpecialAbility.h"
#include "GameLogic/Module/StealthDetectorUpdate.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/Module/SubObjectsUpgrade.h"
#include "GameLogic/Module/SupplyCenterDockUpdate.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"
#include "GameLogic/Module/SupplyWarehouseDockUpdate.h"
#include "GameLogic/Module/ToppleUpdate.h"
#include "GameLogic/Module/TransportContain.h"
#include "GameLogic/Module/TunnelContain.h"
#include "GameLogic/Module/UnitCrateCollide.h"
#include "GameLogic/Module/UnpauseSpecialPowerUpgrade.h"
#include "GameLogic/Module/VeterancyCrateCollide.h"
#include "GameLogic/Module/WanderAIUpdate.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Object/RA3GeometryInfo.h"

#include <algorithm>
#include <sstream>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace
{

const float kSagePi = 3.14159265358979f;

const char *const kRA3LocomotorAppearanceNames[] =
{
	"TWO_LEGS", "FOUR_WHEELS", "HOVER", "HOVER_TANK", "WINGS", "HORDE", "HUGE_TWO_LEGS", "TREADS", "SHIP", "OTHER",
	nullptr
};

const char *const kRA3LocoZNames[] =
{
	"NO_MOTIVE_FORCE", "SEA_LEVEL", "SURFACE_RELATIVE_HEIGHT_ALLOW_ZERO_HEIGHT", "SURFACE_RELATIVE_HEIGHT", "ABSOLUTE_HEIGHT",
	"FIXED_SURFACE_RELATIVE_HEIGHT", "FIXED_ABSOLUTE_HEIGHT", "RELATIVE_TO_GROUND_AND_BUILDINGS", "SMOOTH_RELATIVE_TO_HIGHEST_LAYER",
	"FLOATING_Z", "SCALING_WALLS", "DO_NOT_MODIFY_HEIGHT", "SEA_LEVEL_SMOOTH_Z",
	nullptr
};

bool flagBitSet(const std::vector<uint32_t> &words, int bit)
{
	return bit >= 0 && (size_t)(bit / 32) < words.size() && ((words[bit / 32] >> (bit % 32)) & 1u) != 0;
}

int sageEnumVal(const Sage::EnumName *table, const char *name)
{
	for (; table && table->name; ++table)
	{
		if (strcmp(table->name, name) == 0)
			return table->value;
	}
	return -1;
}

int indexInList(const char *name, const char *const *list)
{
	if (!name || !list)
		return -1;
	for (int i = 0; list[i] != nullptr; ++i)
	{
		if (_stricmp(name, list[i]) == 0)
			return i;
	}
	return -1;
}

void assignAsciiVec(const std::vector<std::string> &src, std::vector<AsciiString> &dst)
{
	dst.clear();
	dst.reserve(src.size());
	for (const std::string &s : src)
		dst.push_back(AsciiString(s.c_str()));
}

AsciiString firstTokenAscii(const std::string &s)
{
	size_t p = 0;
	while (p < s.size() && (s[p] == ' ' || s[p] == '\t' || s[p] == '\r' || s[p] == '\n'))
		++p;
	size_t e = p;
	while (e < s.size() && s[e] != ' ' && s[e] != '\t' && s[e] != '\r' && s[e] != '\n')
		++e;
	return AsciiString(s.substr(p, e - p).c_str());
}

const Sage::Asset *resolveTypedRef(const Sage::TokenObject &o, const char *field, const char *type, const Sage::ImportOptions &opt)
{
	if (const Sage::Asset *a = o.getRef(field))
	{
		if (a->typeId == Sage::hash(type))
			return a;
	}
	if (!opt.find)
		return nullptr;
	const uint32_t id = o.getU32(field);
	return id ? opt.find(type, id) : nullptr;
}

std::string readEvaName(const Sage::TokenObject &o, const char *field, const Sage::ImportOptions &opt)
{
	if (o.isStructure())
	{
		const Sage::XmlField *f = o.view().field(field);
		if (f && f->value == Sage::XV_STRING)
			return o.getString(field);
	}
	const Sage::Asset *a = resolveTypedRef(o, field, "EvaEvent", opt);
	return a ? std::string(a->instanceName()) : std::string();
}

void collectStatusNames(const Sage::TokenObject &t, const char *field, std::vector<AsciiString> &dst)
{
	if (!t.has(field))
		return;
	const std::vector<uint32_t> words = t.getFlags(field, Sage::ObjectStatusWords);
	std::vector<AsciiString> found;
	for (const Sage::EnumName *e = Sage::ObjectStatusNames; e->name; ++e)
	{
		if (flagBitSet(words, e->value))
			found.push_back(AsciiString(e->name));
	}
	if (!found.empty())
		dst = std::move(found);
}

bool ra3LocoXsdBindOn()
{
	if (GGC_LOGIC_ENV("GGC_RA3_LOCO_XSD_OLD") && GGC_LOGIC_ENV("GGC_RA3_LOCO_XSD_OLD")[0] == '1')
		return false;
	if (Sage::isUprisingData() &&
		((GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD") && GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD")[0] == '1') ||
		 (GGC_LOGIC_ENV("GGC_RAU_LOCOMOTOR_OLD") && GGC_LOGIC_ENV("GGC_RAU_LOCOMOTOR_OLD")[0] == '1')))
		return false;
	return true;
}

} // namespace

Bool SageBinaryBinder::directBinaryOn()
{
	if (GGC_LOGIC_ENV("GGC_SAGE_INI_IMPORT_OLD") && GGC_LOGIC_ENV("GGC_SAGE_INI_IMPORT_OLD")[0] == '1')
		return FALSE;
	const char *skip = GGC_LOGIC_ENV("RA3_IMPORT_SKIP");
	if (skip && *skip)
		return FALSE;
	const char *dump1 = getenv("GGC_RA3_INI_DUMP");
	if (dump1 && *dump1)
		return FALSE;
	const char *dump2 = getenv("RA3_DUMP_INI");
	if (dump2 && *dump2)
		return FALSE;
	const char *impAll = getenv("RA3_IMPORT_ALL");
	if (impAll && strcmp(impAll, "dump") == 0)
		return FALSE;
	return TRUE;
}

Real SageBinaryBinder::iniQuantizeNum(float v)
{
	if (fabsf(v) >= 2147483648.0f)	// (more than an int: as it is)
		return v;
	if (fabsf(v - roundf(v)) < 1e-4f)
		return (Real)(int)roundf(v);
	char b[32];
	snprintf(b, sizeof(b), "%.4f", v);
	char *e = b + strlen(b) - 1;
	while (*e == '0')
		*e-- = 0;
	if (*e == '.')
		*e = 0;
	return INI::scanReal(b);
}

Real SageBinaryBinder::percentToReal(float fraction)
{
	return iniQuantizeNum(fraction * 100.0f) / 100.0f;
}

Real SageBinaryBinder::velocityToPerFrame(float unitsPerSec)
{
	return ConvertVelocityInSecsToFrames(iniQuantizeNum(unitsPerSec));
}

Real SageBinaryBinder::accelToPerFrameSq(float unitsPerSecSq)
{
	return ConvertAccelerationInSecsToFrames(iniQuantizeNum(unitsPerSecSq));
}

Real SageBinaryBinder::degPerSecToRadPerFrame(float degPerSec)
{
	return ConvertAngularVelocityInDegreesPerSecToRadsPerFrame(iniQuantizeNum(degPerSec));
}

Real SageBinaryBinder::degToRad(float deg)
{
	const Real kRadsPerDegree = PI / 180.0f;
	return iniQuantizeNum(deg) * kRadsPerDegree;
}

UnsignedInt SageBinaryBinder::secondsToFramesDuration(float seconds)
{
	const int ms = (int)roundf(seconds * 1000.0f);
	const UnsignedInt uMs = ms > 0 ? (UnsignedInt)ms : 0u;
	return (UnsignedInt)ceilf(ConvertDurationFromMsecsToFrames((Real)uMs));
}

UnsignedInt SageBinaryBinder::msToFramesDuration(UnsignedInt uMs)
{
	return (UnsignedInt)ceilf(ConvertDurationFromMsecsToFrames((Real)uMs));
}

void SageBinaryBinder::bindUpgrades(const Sage::ImportResult &r)
{
	if (!TheNameKeyGenerator || r.binaryUpgrades.empty())
		return;
	if (!TheRA3UpgradeCenter)
		return;
	for (const Sage::BinaryUpgradeItem &item : r.binaryUpgrades)
	{
		const Sage::Game game = SageAssetManager::gameForEngineName(item.name.c_str());
		RA3UpgradeTemplate *upg = TheRA3UpgradeCenter->createOrGet(item.name.c_str(), game);
		if (upg && item.asset && item.asset->data && upg->getInstanceId() == 0)
			upg->initFromAsset(*item.asset, game, item.name.c_str());
	}
	return;
	if (!TheUpgradeCenter)
		return;
	for (const Sage::BinaryUpgradeItem &item : r.binaryUpgrades)
	{
		const NameKeyType key = TheNameKeyGenerator->nameToKey(item.name.c_str());
		UpgradeTemplate *upg = TheUpgradeCenter->findNonConstUpgradeByKey(key);
		if (!upg)
			upg = TheUpgradeCenter->newUpgrade(AsciiString(item.name.c_str()));
		if (!upg)
			continue;
		uint32_t type = 1;
		float buildTime = 0.0f;
		int32_t cost = 0;
		if (item.asset && item.asset->data)
		{
			const Sage::TokenObject t = Sage::TokenObject::root(*item.asset);
			type = t.getU32("Type", 1);
			buildTime = t.getFloat("BuildTime");
			cost = t.getInt("BuildCost");
		}
		upg->m_type = (type == 0) ? UPGRADE_TYPE_PLAYER : UPGRADE_TYPE_OBJECT;
		upg->m_buildTime = iniQuantizeNum(buildTime);
		upg->m_cost = (Int)cost;
	}
}

void SageBinaryBinder::bindSpecialPowers(const Sage::ImportResult &r, const Sage::ImportOptions &opt)
{
	(void)opt;
	if (r.binarySpecialPowers.empty())
		return;
	if (!TheRA3SpecialPowerStore)
		return;
	for (const Sage::BinarySpecialPowerItem &item : r.binarySpecialPowers)
	{
		const Sage::Game game = SageAssetManager::gameForEngineName(item.name.c_str());
		RA3SpecialPowerTemplate *sp = TheRA3SpecialPowerStore->createOrGet(item.name.c_str(), game);
		if (sp && item.asset && item.asset->data && sp->getInstanceId() == 0)
			sp->initFromAsset(*item.asset, game, item.name.c_str());
	}
	return;
	if (!TheSpecialPowerStore)
		return;
	for (const Sage::BinarySpecialPowerItem &item : r.binarySpecialPowers)
	{
		const AsciiString name(item.name.c_str());
		if (TheSpecialPowerStore->findSpecialPowerTemplatePrivate(name) != nullptr)
			continue;
		SpecialPowerTemplate *sp = newInstance(SpecialPowerTemplate);
		const SpecialPowerTemplate *defaultTemplate = TheSpecialPowerStore->findSpecialPowerTemplate("DefaultSpecialPower");
		if (defaultTemplate)
			*sp = *defaultTemplate;
		sp->friend_setNameAndID(name, ++TheSpecialPowerStore->m_nextSpecialPowerID);
		TheSpecialPowerStore->m_specialPowerTemplates.push_back(sp);

		const Sage::TokenObject t = (item.asset && item.asset->data) ? Sage::TokenObject::root(*item.asset) : Sage::TokenObject();
		const float reload = t.getFloat("ReloadTime");
		const float cursorRadius = t.getFloat("RadiusCursorRadius");

		sp->m_reloadTime = secondsToFramesDuration(reload);
		if (cursorRadius > 0.0f)
			sp->m_radiusCursorRadius = iniQuantizeNum(cursorRadius);
		if (t.getFloat("ViewObjectDuration") > 0.0f)
			sp->m_viewObjectDuration = secondsToFramesDuration(t.getFloat("ViewObjectDuration"));
		if (t.getFloat("ViewObjectRange") > 0.0f)
			sp->m_viewObjectRange = iniQuantizeNum(t.getFloat("ViewObjectRange"));

		if (!item.requiredScience.empty() && TheScienceStore)
			sp->m_requiredScience = INI::scanScience(item.requiredScience.c_str());

		auto bindAudioRef = [](const Sage::Asset *a, AudioEventRTS &sound)
		{
			if (!a)
				return;
			const char *evName = a->instanceName();
			if (evName && _stricmp(evName, "NoSound") != 0)
				sound.setEventName(AsciiString(evName));
			if (TheAudio)
				TheAudio->getInfoForAudioEvent(&sound);
		};
		bindAudioRef(t.getRef("InitiateSound"), sp->m_initiateSound);
		bindAudioRef(t.getRef("InitiateAtLocationSound"), sp->m_initiateAtLocationSound);
	}
}

void SageBinaryBinder::bindArmors(const Sage::ImportResult &r)
{
	if (!TheNameKeyGenerator || r.binaryArmors.empty())
		return;
	for (const Sage::BinaryArmorItem &item : r.binaryArmors)
	{
		if (!item.asset)
			continue;
		const Sage::Game game = SageAssetManager::gameForEngineName(item.name.c_str());
		if (TheRA3ArmorTemplateStore)
		{
			RA3ArmorTemplate &ra3Tmpl = TheRA3ArmorTemplateStore->createOrReplace(item.name.c_str());
			ra3Tmpl.initFromAsset(*item.asset, game);
			continue;
		}
		if (!TheArmorStore)
			continue;
		INI ini;
		const Sage::TokenObject t = Sage::TokenObject::root(*item.asset);
		std::string buf = "Armor " + item.name + "\n";
		char line[128];
		snprintf(line, sizeof(line), "  Armor = DEFAULT %.4g%%\n", (double)(t.getFloat("Default", 1.0f) * 100.0f));
		buf += line;
		for (const Sage::TokenObject &e : t.list("Armor"))
		{
			bool isStandIn = false;
			const char *dmgName = Sage::mapEngineDamageType(e.getInt("Damage"), &isStandIn);
			if (isStandIn || !dmgName)
				continue;
			snprintf(line, sizeof(line), "  Armor = %s %.4g%%\n", dmgName, (double)(e.getFloat("Percent", 1.0f) * 100.0f));
			buf += line;
		}
		buf += "End\n";
		ini.loadFromMemory(AsciiString(item.name.c_str()), buf.c_str(), buf.size(), INI_LOAD_OVERWRITE, nullptr);
	}
}

void SageBinaryBinder::bindLocomotors(const Sage::ImportResult &r, const Sage::ImportOptions &opt)
{
	if (!TheNameKeyGenerator)
		return;
	if (!r.binaryRA3Locomotors.empty() && TheRA3LocomotorTemplateStore)
	{
		for (const Sage::BinaryRA3LocomotorItem &item : r.binaryRA3Locomotors)
		{
			if (!item.asset)
				continue;
			if (TheRA3LocomotorTemplateStore->findLocomotorTemplate(item.name.c_str()) != nullptr)
				continue;
			RA3LocomotorTemplate &ra3Tmpl = TheRA3LocomotorTemplateStore->createOrReplace(item.name.c_str());
			ra3Tmpl.initFromAsset(*item.asset, opt, item.name.c_str(), item.waterTransitionFxName.c_str());
		}
	}
	if (!TheLocomotorStore || r.binaryLocomotors.empty())
		return;
	for (const Sage::BinaryLocomotorItem &item : r.binaryLocomotors)
	{
		if (!item.asset)
			continue;
		const NameKeyType namekey = TheNameKeyGenerator->nameToKey(item.name.c_str());
		Bool isOverride = FALSE;
		LocomotorTemplate *loco = TheLocomotorStore->findLocomotorTemplate(namekey);
		if (loco)
			isOverride = TRUE;
		else
			loco = newInstance(LocomotorTemplate);
		loco->friend_setName(AsciiString(item.name.c_str()));

		const Sage::TokenObject t = item.asset->data ? Sage::TokenObject::root(*item.asset) : Sage::TokenObject();
		auto f = [&](const char *field) { return t.getFloat(field); };
		auto b = [&](const char *field) { return t.getBool(field); };
		const float speed = item.speed;
		const float gravityMult = item.gravityMult;
		const uint32_t surfaces = t.getU32("Surfaces", 1);
		const int appearance = t.getInt("Appearance", 1);
		const char *app = Sage::enumName(Sage::AppearanceNames, appearance);
		const bool squadHovers = item.squad && Sage::structuredGame(Sage::currentGame()) && app && strcmp(app, "WINGS") == 0;

		const int deepWaterBit = sageEnumVal(Sage::LocomotorSurfaceNames, "DEEP_WATER");
		const int airBit = sageEnumVal(Sage::LocomotorSurfaceNames, "AIR");
		LocomotorSurfaceTypeMask surfMask = 0;
		for (int bit = 0; bit < 5; ++bit)
		{
			if (((surfaces >> bit) & 1u) != 0 || (bit == 1 && deepWaterBit >= 0 && ((surfaces >> deepWaterBit) & 1u) != 0))
				surfMask |= (1 << bit);
		}
		if (surfMask == 0)
			surfMask = LOCOMOTORSURFACE_GROUND;
		loco->m_surfaces = surfMask;

		const int behaviorZ = t.getInt("BehaviorZ");
		const char *zName = Sage::enumName(Sage::LocoZNames, behaviorZ);
		const bool air = airBit >= 0 && ((surfaces >> airBit) & 1u) != 0;
		const bool seaLevel = zName && (strcmp(zName, "SEA_LEVEL") == 0 || strcmp(zName, "SEA_LEVEL_SMOOTH_Z") == 0);

		LocomotorBehaviorZ engineZ = seaLevel ? Z_SEA_LEVEL : Z_NO_Z_MOTIVE_FORCE;
		if (air && zName)
		{
			if (strcmp(zName, "SURFACE_RELATIVE_HEIGHT") == 0 || strcmp(zName, "SURFACE_RELATIVE_HEIGHT_ALLOW_ZERO_HEIGHT") == 0)
				engineZ = Z_SURFACE_RELATIVE_HEIGHT;
			else if (strcmp(zName, "ABSOLUTE_HEIGHT") == 0)
				engineZ = Z_ABSOLUTE_HEIGHT;
			else if (strcmp(zName, "FIXED_SURFACE_RELATIVE_HEIGHT") == 0)
				engineZ = Z_FIXED_SURFACE_RELATIVE_HEIGHT;
			else if (strcmp(zName, "FIXED_ABSOLUTE_HEIGHT") == 0)
				engineZ = Z_FIXED_ABSOLUTE_HEIGHT;
			else if (strcmp(zName, "RELATIVE_TO_GROUND_AND_BUILDINGS") == 0)
				engineZ = Z_RELATIVE_TO_GROUND_AND_BUILDINGS;
			else if (strcmp(zName, "SMOOTH_RELATIVE_TO_HIGHEST_LAYER") == 0)
				engineZ = Z_SMOOTH_RELATIVE_TO_HIGHEST_LAYER;
		}

		LocomotorAppearance engineApp = LOCO_TREADS;
		if (app)
		{
			if (strcmp(app, "TWO_LEGS") == 0 || strcmp(app, "HUGE_TWO_LEGS") == 0 ||
			    strcmp(app, "HORDE") == 0 || strcmp(app, "MECHAPEDE") == 0)
				engineApp = LOCO_LEGS_TWO;
			else if (strcmp(app, "FOUR_WHEELS") == 0)
				engineApp = LOCO_WHEELS_FOUR;
			else if (strcmp(app, "HOVER") == 0 || strcmp(app, "HOVER_TANK") == 0 || strcmp(app, "SHIP") == 0)
				engineApp = LOCO_HOVER;
			else if (strcmp(app, "WINGS") == 0)
				engineApp = squadHovers ? LOCO_HOVER : LOCO_WINGS;
			else if (strcmp(app, "OTHER") == 0 || strcmp(app, "MECHAPEDE_HORDE") == 0)
				engineApp = LOCO_OTHER;
		}

		const float damagedPct = f("MaxSpeedDamaged");
		const float turnTime = f("TurnTimeSeconds");
		const float turnTimeDamaged = f("TurnTimeDamagedSeconds");
		const float accelS = f("AccelerationSeconds");
		const float brakeS = f("BrakingSeconds");
		const float turnRate = turnTime <= 0.01f ? 360.0f : (180.0f / turnTime);
		const float turnRateDamaged = turnTimeDamaged <= 0.01f ? turnRate : (180.0f / turnTimeDamaged);
		const float accel = speed / (accelS > 0.05f ? accelS : 0.05f);
		const float brake = speed / (brakeS > 0.05f ? brakeS : 0.05f);

		loco->m_maxSpeed = velocityToPerFrame(speed);
		loco->m_maxSpeedDamaged = velocityToPerFrame(speed * (damagedPct > 0.0f ? damagedPct : 1.0f));
		loco->m_maxTurnRate = degPerSecToRadPerFrame(turnRate);
		loco->m_maxTurnRateDamaged = degPerSecToRadPerFrame(turnRateDamaged);
		loco->m_acceleration = accelToPerFrameSq(accel);
		loco->m_accelerationDamaged = accelToPerFrameSq(accel);
		if (brake > 0.0f)
			loco->m_braking = accelToPerFrameSq(brake);
		loco->m_minTurnSpeed = velocityToPerFrame(speed * f("MinTurnSpeed"));
		loco->m_behaviorZ = engineZ;

		if (seaLevel && f("PreferredHeight") != 0.0f)
			loco->m_preferredHeight = iniQuantizeNum(f("PreferredHeight"));
		if (seaLevel && !air)
			loco->m_apply2DFrictionWhenAirborne = TRUE;

		if (air)
		{
			const float kCc3Gravity = 64.0f * gravityMult;
			const float lift = f("Lift");
			const float liftDamaged = f("LiftDamaged");
			if (f("PreferredHeight") != 0.0f)
				loco->m_preferredHeight = iniQuantizeNum(f("PreferredHeight"));
			if (f("PreferredHeightDamping") > 0.0f)
				loco->m_preferredHeightDamping = iniQuantizeNum(f("PreferredHeightDamping"));
			loco->m_lift = accelToPerFrameSq(lift * kCc3Gravity);
			loco->m_liftDamaged = accelToPerFrameSq((liftDamaged > 0.0f ? liftDamaged : lift) * kCc3Gravity);
			loco->m_allowMotiveForceWhileAirborne = TRUE;
			loco->m_apply2DFrictionWhenAirborne = TRUE;
			if (t.has("AirborneTargetingHeight"))
				loco->m_airborneTargetingHeight = t.getInt("AirborneTargetingHeight");
			if (f("MinSpeed") > 0.0f && !squadHovers)
				loco->m_minSpeed = velocityToPerFrame(speed * std::min(f("MinSpeed"), 1.0f));
			if (f("CirclingRadius") != 0.0f && !squadHovers)
				loco->m_circlingRadius = iniQuantizeNum(f("CirclingRadius"));
		}

		loco->m_appearance = engineApp;
		loco->m_accelPitchLimit = degToRad(f("AccelPitchLimit") * 180.0f / kSagePi);
		loco->m_pitchStiffness = iniQuantizeNum(f("PitchStiffness"));
		loco->m_rollStiffness = iniQuantizeNum(f("RollStiffness"));
		loco->m_pitchDamping = iniQuantizeNum(f("PitchDamping"));
		loco->m_rollDamping = iniQuantizeNum(f("RollDamping"));
		loco->m_forwardAccelCoef = iniQuantizeNum(f("ForwardAccelerationPitchFactor"));
		loco->m_lateralAccelCoef = iniQuantizeNum(f("LateralAccelerationRollFactor"));
		loco->m_turnPivotOffset = iniQuantizeNum(std::max(-1.0f, std::min(1.0f, f("TurnPivotOffset"))));
		loco->m_hasSuspension = b("HasSuspension") ? TRUE : FALSE;
		loco->m_canMoveBackward = b("CanMoveBackward") ? TRUE : FALSE;

		loco->validate();
		if (!isOverride)
			TheLocomotorStore->m_locomotorTemplates[namekey] = loco;
	}
}

void SageBinaryBinder::bindFXLists(const Sage::ImportResult &r)
{
	if (!TheSageFXListStore || r.binaryFXLists.empty())
		return;
	for (const Sage::BinaryFXListItem &item : r.binaryFXLists)
		TheSageFXListStore->bindAlias(item.name.c_str(), item.fxListId);
}

void SageBinaryBinder::bindWeapons(const Sage::ImportResult &r)
{
	if (!TheRA3WeaponStore || r.binaryWeapons.empty())
		return;
	for (const Sage::BinaryWeaponItem &item : r.binaryWeapons)
		TheRA3WeaponStore->bindFromSageBinary(item);
}

void SageBinaryBinder::bindOCLs(const Sage::ImportResult &r)
{
	if (r.binaryOCLs.empty())
		return;
	if (!TheRA3ObjectCreationListStore)
		return;
	for (const Sage::BinaryOCLItem &item : r.binaryOCLs)
		TheRA3ObjectCreationListStore->bindFromSageBinary(item);
	return;
	if (!TheObjectCreationListStore)
		return;
	for (const Sage::BinaryOCLItem &item : r.binaryOCLs)
		TheObjectCreationListStore->bindFromSageBinary(item);
}

void SageBinaryBinder::bindCommands(const std::vector<Sage::BinaryCommandButtonItem> &buttons,
                                    const std::vector<Sage::BinaryCommandSetItem> &sets)
{
	if (!TheControlBar)
		return;
	for (const Sage::BinaryCommandButtonItem &b : buttons)
	{
		const AsciiString name(b.name.c_str());
		CommandButton *button = TheControlBar->findNonConstCommandButton(name);
		if (!button)
			button = TheControlBar->newCommandButton(name);
		if (!button)
			continue;
		switch (b.kind)
		{
		case Sage::BinaryCommandButtonItem::CMD_OBJECT_UPGRADE:
			button->m_command = GUI_COMMAND_OBJECT_UPGRADE;
			button->m_upgradeTemplate = TheUpgradeCenter ? TheUpgradeCenter->findUpgrade(AsciiString(b.targetName.c_str())) : nullptr;
			break;
		case Sage::BinaryCommandButtonItem::CMD_PLAYER_UPGRADE:
			button->m_command = GUI_COMMAND_PLAYER_UPGRADE;
			button->m_upgradeTemplate = TheUpgradeCenter ? TheUpgradeCenter->findUpgrade(AsciiString(b.targetName.c_str())) : nullptr;
			break;
		case Sage::BinaryCommandButtonItem::CMD_DOZER_CONSTRUCT:
			button->m_command = GUI_COMMAND_DOZER_CONSTRUCT;
			button->m_thingTemplate = TheThingFactory ? TheThingFactory->findTemplate(AsciiString(b.targetName.c_str())) : nullptr;
			break;
		case Sage::BinaryCommandButtonItem::CMD_UNIT_BUILD:
		default:
			button->m_command = GUI_COMMAND_UNIT_BUILD;
			button->m_thingTemplate = TheThingFactory ? TheThingFactory->findTemplate(AsciiString(b.targetName.c_str())) : nullptr;
			break;
		}
	}
	for (const Sage::BinaryCommandSetItem &s : sets)
	{
		const AsciiString name(s.name.c_str());
		CommandSet *commandSet = TheControlBar->findNonConstCommandSet(name);
		if (!commandSet)
			commandSet = TheControlBar->newCommandSet(name);
		else
		{
			for (Int i = 0; i < MAX_COMMANDS_PER_SET; ++i)
				commandSet->m_command[i] = nullptr;
		}
		if (!commandSet)
			continue;
		for (const auto &entry : s.slots)
		{
			const Int slot = entry.first;
			if (slot >= 1 && slot <= MAX_COMMANDS_PER_SET)
				commandSet->m_command[slot - 1] = TheControlBar->findCommandButton(AsciiString(entry.second.c_str()));
		}
	}
}

namespace
{

const char *const kBinderDeathNames[] =
{
	"NORMAL", "NONE", "CRUSHED", "BURNED", "EXPLODED", "POISONED", "TOPPLED", "FLOODED",
	"SUICIDED", "LASERED", "DETONATED", "SPLATTED", "POISONED_BETA", "EXTRA_2", "EXTRA_3", "EXTRA_4",
	"EXTRA_5", "EXTRA_6", "EXTRA_7", "EXTRA_8", "POISONED_GAMMA", "ELECTROCUTED", "STABBED", "IRRADIATED",
	"BITTEN", "CATALYST", "SHATTERED", "FADED", "INTERNAL_DESTRUCTION", "KNOCKBACK", "SUPERNATURAL", "PRODUCTION_CANCELLED",
	nullptr
};
static_assert(ARRAY_SIZE(kBinderDeathNames) == DEATH_NUM_TYPES + 1, "Incorrect death names array size");

const char *const kBinderWeaponSlotNames[] =
{
	"PRIMARY", "SECONDARY", "TERTIARY",
	"RA3_SLOT4", "RA3_SLOT5", "RA3_SLOT6", "RA3_SLOT7", "RA3_SLOT8",
	"RA3_SLOT9", "RA3_SLOT10", "RA3_SLOT11", "RA3_SLOT12",
	nullptr
};

const char *const kBinderLocomotorSetNames[] =
{
	"SET_NORMAL", "SET_NORMAL_UPGRADED", "SET_FREEFALL", "SET_WANDER", "SET_PANIC",
	"SET_TAXIING", "SET_SUPERSONIC", "SET_SLUGGISH", "SET_ATTACKING",
	"SET_EXITING_PRODUCTION", "SET_SPECIALABILITY_ACTIVE",
	nullptr
};
static_assert(ARRAY_SIZE(kBinderLocomotorSetNames) == LOCOMOTORSET_COUNT + 1, "Incorrect locomotor set array size");

Int mapTTAudioFieldIndex(const std::string &name)
{
	struct Entry { const char *key; Int idx; };
	static const Entry kTable[] = {
		{ "VoiceSelect", TTAUDIO_voiceSelect },
		{ "VoiceGroupSelect", TTAUDIO_voiceGroupSelect },
		{ "VoiceMove", TTAUDIO_voiceMove },
		{ "VoiceAttack", TTAUDIO_voiceAttack },
		{ "VoiceEnter", TTAUDIO_voiceEnter },
		{ "VoiceFear", TTAUDIO_voiceFear },
		{ "VoiceSelectElite", TTAUDIO_voiceSelectElite },
		{ "VoiceCreated", TTAUDIO_voiceCreated },
		{ "VoiceTaskUnable", TTAUDIO_voiceTaskUnable },
		{ "VoiceTaskComplete", TTAUDIO_voiceTaskComplete },
		{ "VoiceMeetEnemy", TTAUDIO_voiceMeetEnemy },
		{ "VoiceGarrison", TTAUDIO_voiceGarrison },
#ifdef ALLOW_SURRENDER
		{ "VoiceSurrender", TTAUDIO_voiceSurrender },
#endif
		{ "VoiceDefect", TTAUDIO_voiceDefect },
		{ "VoiceAttackSpecial", TTAUDIO_voiceAttackSpecial },
		{ "VoiceAttackAir", TTAUDIO_voiceAttackAir },
		{ "VoiceGuard", TTAUDIO_voiceGuard },
		{ "SoundMoveStart", TTAUDIO_soundMoveStart },
		{ "SoundMoveStartDamaged", TTAUDIO_soundMoveStartDamaged },
		{ "SoundMoveLoop", TTAUDIO_soundMoveLoop },
		{ "SoundMoveLoopDamaged", TTAUDIO_soundMoveLoopDamaged },
		{ "SoundAmbient", TTAUDIO_soundAmbient },
		{ "SoundAmbientDamaged", TTAUDIO_soundAmbientDamaged },
		{ "SoundAmbientReallyDamaged", TTAUDIO_soundAmbientReallyDamaged },
		{ "SoundAmbientRubble", TTAUDIO_soundAmbientRubble },
		{ "SoundStealthOn", TTAUDIO_soundStealthOn },
		{ "SoundStealthOff", TTAUDIO_soundStealthOff },
		{ "SoundCreated", TTAUDIO_soundCreated },
		{ "SoundOnDamaged", TTAUDIO_soundOnDamaged },
		{ "SoundOnReallyDamaged", TTAUDIO_soundOnReallyDamaged },
		{ "SoundEnter", TTAUDIO_soundEnter },
		{ "SoundExit", TTAUDIO_soundExit },
		{ "SoundPromotedVeteran", TTAUDIO_soundPromotedVeteran },
		{ "SoundPromotedElite", TTAUDIO_soundPromotedElite },
		{ "SoundPromotedHero", TTAUDIO_soundPromotedHero },
		{ "SoundFallingFromPlane", TTAUDIO_soundFalling },
	};
	for (size_t i = 0; i < ARRAY_SIZE(kTable); ++i)
		if (name == kTable[i].key)
			return kTable[i].idx;
	return -1;
}

GeometryType mapGeometryType(const std::string &typeName)
{
	if (typeName == "BOX")
		return GEOMETRY_BOX;
	if (typeName == "CYLINDER")
		return GEOMETRY_CYLINDER;
	return GEOMETRY_SPHERE;
}

DeathTypeFlags parseDeathTypeFlagsSpec(const std::string &spec)
{
	DeathTypeFlags flags = DEATH_TYPE_FLAGS_ALL;
	size_t p = 0;
	while (p < spec.size())
	{
		while (p < spec.size() && spec[p] == ' ')
			++p;
		size_t e = p;
		while (e < spec.size() && spec[e] != ' ')
			++e;
		if (e > p)
		{
			const std::string tok = spec.substr(p, e - p);
			if (_stricmp(tok.c_str(), "ALL") == 0)
				flags = DEATH_TYPE_FLAGS_ALL;
			else if (_stricmp(tok.c_str(), "NONE") == 0)
				flags = DEATH_TYPE_FLAGS_NONE;
			else if (tok[0] == '+')
			{
				const int dt = indexInList(tok.c_str() + 1, kBinderDeathNames);
				if (dt >= 0)
					flags = setDeathTypeFlag(flags, (DeathType)dt);
			}
			else if (tok[0] == '-')
			{
				const int dt = indexInList(tok.c_str() + 1, kBinderDeathNames);
				if (dt >= 0)
					flags = clearDeathTypeFlag(flags, (DeathType)dt);
			}
		}
		p = e;
	}
	return flags;
}

void bindZHDieMuxData(const Sage::BinaryDieMuxSpec &src, DieMuxData &dst)
{
	if (!src.deathTypesSpec.empty())
		dst.m_deathTypes = parseDeathTypeFlagsSpec(src.deathTypesSpec);
	if (!src.veterancyLevelsSpec.empty())
	{
		VeterancyLevelFlags vflags = VETERANCY_LEVEL_FLAGS_ALL;
		size_t p = 0;
		while (p < src.veterancyLevelsSpec.size())
		{
			while (p < src.veterancyLevelsSpec.size() && src.veterancyLevelsSpec[p] == ' ')
				++p;
			size_t e = p;
			while (e < src.veterancyLevelsSpec.size() && src.veterancyLevelsSpec[e] != ' ')
				++e;
			if (e > p)
			{
				const std::string tok = src.veterancyLevelsSpec.substr(p, e - p);
				if (_stricmp(tok.c_str(), "ALL") == 0)
					vflags = VETERANCY_LEVEL_FLAGS_ALL;
				else if (_stricmp(tok.c_str(), "NONE") == 0)
					vflags = VETERANCY_LEVEL_FLAGS_NONE;
				else if (tok[0] == '+')
				{
					const int vl = indexInList(tok.c_str() + 1, TheVeterancyNames);
					if (vl >= 0)
						vflags = setVeterancyLevelFlag(vflags, (VeterancyLevel)vl);
				}
				else if (tok[0] == '-')
				{
					const int vl = indexInList(tok.c_str() + 1, TheVeterancyNames);
					if (vl >= 0)
						vflags = clearVeterancyLevelFlag(vflags, (VeterancyLevel)vl);
				}
			}
			p = e;
		}
		dst.m_veterancyLevels = vflags;
	}
	if (!src.exemptStatus.empty())
	{
		dst.m_exemptStatus.clear();
		for (const std::string &s : src.exemptStatus)
		{
			const Int bit = ObjectStatusMaskType::getSingleBitFromName(s.c_str());
			if (bit >= 0)
				dst.m_exemptStatus.set((ObjectStatusTypes)bit);
		}
	}
	if (!src.requiredStatus.empty())
	{
		dst.m_requiredStatus.clear();
		for (const std::string &s : src.requiredStatus)
		{
			const Int bit = ObjectStatusMaskType::getSingleBitFromName(s.c_str());
			if (bit >= 0)
				dst.m_requiredStatus.set((ObjectStatusTypes)bit);
		}
	}
}

void bindRA3DieMuxData(const Sage::BinaryDieMuxSpec &src, RA3DieMuxData &dst)
{
	if (!src.deathTypesSpec.empty())
		dst.m_deathTypes = parseDeathTypeFlagsSpec(src.deathTypesSpec);
	if (!src.veterancyLevelsSpec.empty())
	{
		VeterancyLevelFlags vflags = VETERANCY_LEVEL_FLAGS_ALL;
		size_t p = 0;
		while (p < src.veterancyLevelsSpec.size())
		{
			while (p < src.veterancyLevelsSpec.size() && src.veterancyLevelsSpec[p] == ' ')
				++p;
			size_t e = p;
			while (e < src.veterancyLevelsSpec.size() && src.veterancyLevelsSpec[e] != ' ')
				++e;
			if (e > p)
			{
				const std::string tok = src.veterancyLevelsSpec.substr(p, e - p);
				if (_stricmp(tok.c_str(), "ALL") == 0)
					vflags = VETERANCY_LEVEL_FLAGS_ALL;
				else if (_stricmp(tok.c_str(), "NONE") == 0)
					vflags = VETERANCY_LEVEL_FLAGS_NONE;
				else if (tok[0] == '+')
				{
					const int vl = indexInList(tok.c_str() + 1, TheVeterancyNames);
					if (vl >= 0)
						vflags = setVeterancyLevelFlag(vflags, (VeterancyLevel)vl);
				}
				else if (tok[0] == '-')
				{
					const int vl = indexInList(tok.c_str() + 1, TheVeterancyNames);
					if (vl >= 0)
						vflags = clearVeterancyLevelFlag(vflags, (VeterancyLevel)vl);
				}
			}
			p = e;
		}
		dst.m_veterancyLevels = vflags;
	}
	if (!src.exemptStatus.empty())
	{
		dst.m_exemptStatus.clear();
		for (const std::string &s : src.exemptStatus)
		{
			const Int bit = ObjectStatusMaskType::getSingleBitFromName(s.c_str());
			if (bit >= 0)
				dst.m_exemptStatus.set((ObjectStatusTypes)bit);
		}
	}
	if (!src.requiredStatus.empty())
	{
		dst.m_requiredStatus.clear();
		for (const std::string &s : src.requiredStatus)
		{
			const Int bit = ObjectStatusMaskType::getSingleBitFromName(s.c_str());
			if (bit >= 0)
				dst.m_requiredStatus.set((ObjectStatusTypes)bit);
		}
	}
	for (const std::string &s : src.ra3ExemptStatus)
		dst.m_ra3ExemptStatus.push_back(AsciiString(s.c_str()));
	for (const std::string &s : src.ra3RequiredStatus)
		dst.m_ra3RequiredStatus.push_back(AsciiString(s.c_str()));
	for (const std::string &s : src.ra3UpgradeRequired)
		dst.m_ra3UpgradeRequired.push_back(AsciiString(s.c_str()));
	for (const std::string &s : src.ra3UpgradeForbidden)
		dst.m_ra3UpgradeForbidden.push_back(AsciiString(s.c_str()));
}

void bindZHUpgradeMuxData(const Sage::BinaryUpgradeMuxSpec &src, UpgradeMuxData &dst)
{
	if (!src.triggeredBy.empty())
		assignAsciiVec(src.triggeredBy, dst.m_activationUpgradeNames);
	if (!src.conflictsWith.empty())
		assignAsciiVec(src.conflictsWith, dst.m_conflictingUpgradeNames);
	if (!src.removesUpgrades.empty())
		assignAsciiVec(src.removesUpgrades, dst.m_removalUpgradeNames);
	if (!src.fxListUpgrade.empty() && TheFXListStore)
		dst.m_fxListUpgrade = TheFXListStore->findFXList(src.fxListUpgrade.c_str());
	if (src.requiresAllTriggers)
		dst.m_requiresAllTriggers = TRUE;
}

void bindRA3CustomAnim(const std::string &condition, UnsignedInt frames, RA3UpgradeMuxData::CustomAnim &dst)
{
	if (condition.empty())
		return;
	dst.condition = ModelConditionFlags::getSingleBitFromName(condition.c_str());
	dst.frames = frames;
}

void bindRA3UpgradeMuxData(const Sage::BinaryUpgradeMuxSpec &src, RA3UpgradeMuxData &dst)
{
	bindRA3CustomAnim(src.customAnim, src.customAnimFrames, dst.m_customAnim);
	if (!src.triggeredBy.empty())
		assignAsciiVec(src.triggeredBy, dst.m_activationUpgradeNames);
	if (!src.conflictsWith.empty())
		assignAsciiVec(src.conflictsWith, dst.m_conflictingUpgradeNames);
	if (!src.removesUpgrades.empty())
		assignAsciiVec(src.removesUpgrades, dst.m_removalUpgradeNames);
	if (!src.fxListUpgrade.empty() && TheSageFXListStore)
		dst.m_fxListUpgrade = TheSageFXListStore->findFXList(src.fxListUpgrade.c_str());
	if (src.requiresAllTriggers)
		dst.m_requiresAllTriggers = TRUE;
	if (src.ra3Permanent)
		dst.m_permanent = TRUE;
}

void bindModelConditions(const std::vector<std::string> &names, ModelConditionFlags &dst)
{
	dst.clear();
	for (const std::string &n : names)
	{
		const Int bit = ModelConditionFlags::getSingleBitFromName(n.c_str());
		if (bit >= 0)
			dst.set((ModelConditionFlagType)bit);
	}
}

void bindKindOfMask(const std::vector<std::string> &names, KindOfMaskType &dst)
{
	dst.clear();
	for (const std::string &n : names)
	{
		const Int bit = KindOfMaskType::getSingleBitFromName(n.c_str());
		if (bit >= 0)
			dst.set((KindOfType)bit);
	}
}

void bindZHSpecialPowerBaseData(const Sage::BinarySpecialPowerBaseSpec &src, SpecialPowerModuleData *dst)
{
	if (!src.specialPowerTemplate.empty() && TheSpecialPowerStore)
		dst->m_specialPowerTemplate = TheSpecialPowerStore->findSpecialPowerTemplate(AsciiString(src.specialPowerTemplate.c_str()));
	dst->m_updateModuleStartsAttack = src.updateModuleStartsAttack ? TRUE : FALSE;
	dst->m_startsPaused = src.startsPaused ? TRUE : FALSE;
	dst->m_startsReady = src.startsReady ? TRUE : FALSE;
	if (!src.initiateSound.empty())
	{
		if (_stricmp(src.initiateSound.c_str(), "NoSound") == 0)
			dst->m_initiateSound.setEventName(AsciiString::TheEmptyString);
		else
			dst->m_initiateSound.setEventName(AsciiString(src.initiateSound.c_str()));
		if (TheAudio)
			TheAudio->getInfoForAudioEvent(&dst->m_initiateSound);
	}
	dst->m_scriptedSpecialPowerOnly = src.scriptedSpecialPowerOnly ? TRUE : FALSE;
}

const RA3SpecialPowerTemplate *findRA3SpecialPowerForBind(const std::string &name)
{
	if (name.empty() || !TheRA3SpecialPowerStore)
		return nullptr;
	const Sage::Game game = SageAssetManager::gameForEngineName(name.c_str());
	const RA3SpecialPowerTemplate *sp = TheRA3SpecialPowerStore->findSpecialPowerTemplate(name.c_str(), game);
	return sp ? sp : TheRA3SpecialPowerStore->createOrGet(name.c_str(), game);
}

void bindRA3SpecialPowerBaseData(const Sage::BinarySpecialPowerBaseSpec &src, RA3SpecialPowerModuleData *dst)
{
	if (!src.specialPowerTemplate.empty())
		dst->m_specialPowerTemplate = findRA3SpecialPowerForBind(src.specialPowerTemplate);
	dst->m_updateModuleStartsAttack = src.updateModuleStartsAttack ? TRUE : FALSE;
	dst->m_startsPaused = src.startsPaused ? TRUE : FALSE;
	dst->m_startsReady = src.startsReady ? TRUE : FALSE;
	if (!src.initiateSound.empty())
	{
		if (_stricmp(src.initiateSound.c_str(), "NoSound") == 0)
			dst->m_initiateSound.setEventName(AsciiString::TheEmptyString);
		else
			dst->m_initiateSound.setEventName(AsciiString(src.initiateSound.c_str()));
		if (TheAudio)
			TheAudio->getInfoForAudioEvent(&dst->m_initiateSound);
	}
	dst->m_scriptedSpecialPowerOnly = src.scriptedSpecialPowerOnly ? TRUE : FALSE;
	if (!src.selfAttributeModifier.empty())
		dst->m_selfAttributeModifier = src.selfAttributeModifier.c_str();
	if (!src.ra3AreaModifier.empty())
		dst->m_areaModifier = src.ra3AreaModifier.c_str();
	if (src.ra3AreaModifierRange != 0.0f)
		dst->m_areaModifierRange = SageBinaryBinder::iniQuantizeNum(src.ra3AreaModifierRange);
	if (!src.ra3AreaModifierAffects.empty())
		assignAsciiVec(src.ra3AreaModifierAffects, dst->m_areaModifierAffects);
	if (!src.ra3SetModelCondition.empty())
		dst->m_setModelCondition = src.ra3SetModelCondition.c_str();
	if (src.ra3SetModelConditionTimeMs > 0)
	{
		dst->m_setModelConditionTime = SageBinaryBinder::msToFramesDuration(src.ra3SetModelConditionTimeMs);
		dst->m_setModelConditionMs = src.ra3SetModelConditionTimeMs;
	}
	if (src.hasRA3DisabledTypesToIgnore)
	{
		dst->m_disabledTypesToIgnore.clear();
		for (const std::string &dn : src.ra3DisabledTypesToIgnore)
		{
			if (_stricmp(dn.c_str(), "NONE") == 0)
				continue;
			Int bit = DisabledMaskType::getSingleBitFromName(dn.c_str());
			if (bit < 0)
			{
				const std::string full = "DISABLED_" + dn;
				bit = DisabledMaskType::getSingleBitFromName(full.c_str());
			}
			if (bit >= 0)
				dst->m_disabledTypesToIgnore.set((DisabledType)bit, 1);
		}
	}
	if (!src.ra3LeechTrigger.empty())
		dst->m_leechTrigger = src.ra3LeechTrigger.c_str();
	if (!src.ra3LeechFrom.empty())
		dst->m_leechFrom = src.ra3LeechFrom.c_str();
	if (!src.ra3AreaModifierFilter.empty())
		dst->m_areaModifierFilter.parseString(src.ra3AreaModifierFilter.c_str());
	dst->m_ignoreTemporarilyBusy = src.ra3IgnoreTemporarilyBusy ? TRUE : FALSE;
	dst->m_idleWhenStarting = src.ra3IdleWhenStartingPower ? TRUE : FALSE;
	dst->m_objectFilterDistType = src.ra3ObjectFilterDistType;
	if (!src.ra3CanAffectFilter.empty())
	{
		dst->m_canAffectFilter.parseString(src.ra3CanAffectFilter.c_str());
		dst->m_hasCanAffectFilter = TRUE;
	}
}

UnsignedInt abilityMsToFrames(uint32_t ms)
{
	const bool timingOld = GGC_LOGIC_ENV("GGC_RA3_ABILITY_TIMING_OLD") && GGC_LOGIC_ENV("GGC_RA3_ABILITY_TIMING_OLD")[0] == '1';
	if (!timingOld && TheGlobalData  && TheGlobalData->m_ra3Only)
	{
		return ((UnsignedInt)ms * 15u / 1000u) * (UnsignedInt)(LOGICFRAMES_PER_SECOND / 15);
	}
	return SageBinaryBinder::msToFramesDuration(ms);
}

void bindAbilityOptions(const std::vector<uint32_t> &bits, UnsignedInt outWords[2])
{
	outWords[0] = outWords[1] = 0;
	for (uint32_t bit : bits)
	{
		if (bit < 64u)
			outWords[bit / 32u] |= (1u << (bit % 32u));
	}
}

void bindToggleStateLine(const std::string &line, RA3ToggleAbilityUpdateModuleData::State &st)
{
	size_t p = 0;
	while (p < line.size())
	{
		while (p < line.size() && line[p] == ' ')
			++p;
		size_t e = p;
		while (e < line.size() && line[e] != ' ')
			++e;
		if (e > p)
		{
			const std::string tok = line.substr(p, e - p);
			const char *token = tok.c_str();
			if (_strnicmp(token, "STATUS:", 7) == 0)
				st.statuses.push_back(AsciiString(token + 7));
			else if (_strnicmp(token, "CONDITION:", 10) == 0)
			{
				const Int bit = ModelConditionFlags::getSingleBitFromName(token + 10);
				if (bit >= 0)
					st.conditions.set(bit);
			}
			else if (_strnicmp(token, "ARMOR:", 6) == 0)
				st.armorSet = RA3ArmorTemplateSet::flagFromName(token + 6);
			else if (_strnicmp(token, "MODIFIER:", 9) == 0)
				st.modifier = token + 9;
			else if (_strnicmp(token, "SOUND:", 6) == 0)
				st.sound = token + 6;
			else if (_strnicmp(token, "LUA:", 4) == 0)
				st.luaEvent = token + 4;
			else if (_strnicmp(token, "DISABLED:", 9) == 0)
			{
				const char *dis = _stricmp(token + 9, "USER_PARALYZED") != 0 ? token + 9 :
					RA3ObjectExtension::userParalyzed() == DISABLED_SUBDUED ? "SUBDUED" : "PARALYZED";
				AsciiString name("DISABLED_");
				name.concat(dis);
				Int bit = DisabledMaskType::getSingleBitFromName(name.str());
				if (bit < 0)
					bit = DisabledMaskType::getSingleBitFromName(dis);
				if (bit >= 0)
					st.disabled.push_back(bit);
			}
			else if (_strnicmp(token, "WAKE:SWITCHLOCO:", 16) == 0)
			{
				st.ra3WakeSwitchLocoIds.push_back(AsciiString(token + 16));
			}
			else if (_stricmp(token, "SETBYMODULE") == 0)
				st.setByModule = TRUE;
			else if (_strnicmp(token, "AIMODULE:", 9) == 0)
				st.ra3AIModule = token + 9;
			else if (_strnicmp(token, "GEOMETRY:", 9) == 0)
				st.activeGeometries.push_back(AsciiString(token + 9));
			else if (_stricmp(token, "WAKE:LOSEHEALTH") == 0)
				st.ra3WakeLoseHealth = TRUE;
			else if (_stricmp(token, "WAKE:SPIDERHOLE") == 0)
				st.ra3WakeSpiderHole = TRUE;
			else if (_strnicmp(token, "LOCOMOTOR:", 10) == 0)
			{
				const std::string setName = std::string("SET_") + (token + 10);
				const int idx = indexInList(setName.c_str(), kBinderLocomotorSetNames);
				if (idx >= 0)
					st.locomotorSet = idx;
			}
		}
		p = e;
	}
}

void bindAIUpdateData(const Sage::BinaryAIUpdateSpec &src, ModuleData *md)
{
	AIUpdateModuleData *ai = static_cast<AIUpdateModuleData *>(md);
	static const char *const kAutoAcquireNames[] = { "YES", "STEALTHED", "NO", "NOTWHILEATTACKING", "ATTACK_BUILDINGS", nullptr };
	static const char *const kDynamicTargetTypeNames[] = { "NEVER", "ATTACK_MOVE", "AGGRESSIVE_STANCE", "ALWAYS", nullptr };

	for (int t = 0; t < MAX_TURRETS && t < 9; ++t)
	{
		const Sage::BinaryTurretSpec &ts = src.turrets[t];
		if (!ts.present)
			continue;
		RA3TurretAIData *td = newInstance(RA3TurretAIData);
		if (ts.hasTurnRate)
			td->m_turnRate = SageBinaryBinder::degPerSecToRadPerFrame(ts.turnRateDegPerSec);
		if (ts.hasPitchRate)
			td->m_pitchRate = SageBinaryBinder::degPerSecToRadPerFrame(ts.pitchRateDegPerSec);
		if (ts.hasNaturalAngle)
			td->m_naturalTurretAngle = SageBinaryBinder::degToRad(ts.naturalTurretAngleDeg);
		if (ts.hasNaturalPitch)
			td->m_naturalTurretPitch = SageBinaryBinder::degToRad(ts.naturalTurretPitchDeg);
		if (ts.hasFirePitch)
			td->m_firePitch = SageBinaryBinder::degToRad(ts.firePitchDeg);
		if (ts.hasMinPhysicalPitch)
			td->m_minPitch = SageBinaryBinder::degToRad(ts.minPhysicalPitchDeg);
		if (ts.hasGroundUnitPitch)
			td->m_groundUnitPitch = SageBinaryBinder::degToRad(ts.groundUnitPitchDeg);
		for (const std::string &cws : ts.controlledWeaponSlots)
		{
			const int wslot = indexInList(cws.c_str(), kBinderWeaponSlotNames);
			if (wslot >= 0 && wslot < RA3_WEAPONSLOT_COUNT)
				td->m_turretWeaponSlots |= (1u << wslot);
		}
		if (ts.hasAllowsPitch)
			td->m_isAllowsPitch = ts.allowsPitch ? TRUE : FALSE;
		if (ts.hasMinIdleScanAngle)
			td->m_minIdleScanAngle = SageBinaryBinder::degToRad(ts.minIdleScanAngleDeg);
		if (ts.hasMaxIdleScanAngle)
			td->m_maxIdleScanAngle = SageBinaryBinder::degToRad(ts.maxIdleScanAngleDeg);
		if (ts.hasMinIdleScanInterval)
			td->m_minIdleScanInterval = SageBinaryBinder::msToFramesDuration(ts.minIdleScanIntervalMs);
		if (ts.hasMaxIdleScanInterval)
			td->m_maxIdleScanInterval = SageBinaryBinder::msToFramesDuration(ts.maxIdleScanIntervalMs);
		if (ts.hasRecenterTime)
			td->m_recenterTime = SageBinaryBinder::msToFramesDuration(ts.recenterTimeMs);
		if (ts.hasInitiallyDisabled)
			td->m_initiallyDisabled = ts.initiallyDisabled ? TRUE : FALSE;
		if (ts.hasFiresWhileTurning)
			td->m_firesWhileTurning = ts.firesWhileTurning ? TRUE : FALSE;
		td->m_ra3HaltJiggle = SageBinaryBinder::degToRad(ts.ra3HaltJiggleDeg);
		if (ts.hasRA3PitchHeight)
			td->m_ra3PitchHeight = SageBinaryBinder::iniQuantizeNum(ts.ra3PitchHeight);
		if (ts.hasRA3IdleTurnRate)
			td->m_ra3IdleTurnRate = SageBinaryBinder::iniQuantizeNum(ts.ra3IdleTurnRate);
		if (ts.ra3HasMaxDeflection)
		{
			td->m_ra3DeflectionCW = SageBinaryBinder::iniQuantizeNum(ts.ra3DeflectionCWDeg) * PI / 180.0f;
			td->m_ra3DeflectionACW = SageBinaryBinder::iniQuantizeNum(ts.ra3DeflectionACWDeg) * PI / 180.0f;
			td->m_ra3Deflects = TRUE;
		}
		if (ts.hasRA3RecenterOutOfRange)
			td->m_ra3RecenterOutOfRange = ts.ra3RecenterOutOfRange ? TRUE : FALSE;
		for (const std::string &s : ts.ra3InvalidIdleScanStatus)
			td->m_ra3InvalidIdleScanStatus.push_back(AsciiString(s.c_str()));
		for (const std::string &s : ts.ra3HardpointWeapons)
			td->m_ra3HardpointWeapons.push_back(AsciiString(s.c_str()));
		for (const std::string &s : ts.ra3TurretWeapons)
			td->m_ra3TurretWeapons.push_back(AsciiString(s.c_str()));
		if (ts.hasRA3BlindFireDistance)
			td->m_ra3BlindFireDistance = SageBinaryBinder::iniQuantizeNum(ts.ra3BlindFireDistance);
		if (ts.ra3SlotTurret != 0)
			td->m_ra3SlotTurret = ts.ra3SlotTurret;
		td->m_ra3ParentTurret = ts.ra3ParentTurret;
		td->m_ra3PickOutOfArc = ts.ra3PickOutOfArc ? TRUE : FALSE;
		td->m_ra3DynOutOfRange = ts.ra3DynOutOfRange ? TRUE : FALSE;
		if (ts.hasRA3VisionMult)
			td->m_ra3VisionMult = SageBinaryBinder::iniQuantizeNum(ts.ra3VisionMult);
		if (ts.hasRA3ScanDelay)
			td->m_ra3ScanDelay = SageBinaryBinder::iniQuantizeNum(ts.ra3ScanDelay);
		td->m_ra3ReacquireDelay = SageBinaryBinder::iniQuantizeNum(ts.ra3ReacquireDelay);
		td->m_ra3StartupDelay = SageBinaryBinder::iniQuantizeNum(ts.ra3StartupDelay);
		td->m_ra3NoDynamic = ts.ra3NoDynamic ? TRUE : FALSE;
		td->m_ra3TakesNotAuto = ts.ra3TakesNotAuto ? TRUE : FALSE;
		td->m_ra3ActiveInAbility = ts.ra3ActiveInAbility ? TRUE : FALSE;
		td->m_ra3CheckVisionRange = ts.ra3CheckVisionRange ? TRUE : FALSE;
		if (!ts.ra3CompareList.empty())
			td->m_ra3CompareList = ts.ra3CompareList.c_str();
		for (const auto &vr : ts.ra3VisionRules)
		{
			RA3TurretAIData::RA3TurretVisionRule rule;
			rule.mult = SageBinaryBinder::iniQuantizeNum(vr.first);
			if (!vr.second.empty())
				rule.filter.parseString(vr.second.c_str());
			td->m_ra3VisionRules.push_back(rule);
		}
		if (ts.hasRA3ForceRotateHull)
			td->m_ra3ForceRotateHull = ts.ra3ForceRotateHull ? TRUE : FALSE;
		ai->m_turretData[t] = td;
	}

	if (src.hasAutoAcquire)
	{
		UnsignedInt bits = 0;
		for (const std::string &tk : src.autoAcquireTokens)
		{
			const int idx = indexInList(tk.c_str(), kAutoAcquireNames);
			if (idx >= 0)
				bits |= (1u << idx);
		}
		ai->m_autoAcquireEnemiesWhenIdle = bits;
	}
	if (src.hasMoodAttackCheckRate)
		ai->m_moodAttackCheckRate = SageBinaryBinder::msToFramesDuration(src.moodAttackCheckRateMs);
	if (src.hasForbidPlayerCommands)
		ai->m_forbidPlayerCommands = src.forbidPlayerCommands ? TRUE : FALSE;
	if (src.hasTurretsLinked)
		ai->m_turretsLinked = src.turretsLinked ? TRUE : FALSE;
	if (src.hasRA3MachineMode)
		ai->m_stateMachineMode = src.ra3MachineMode;

	if (src.aiKind == Sage::BinaryAIUpdateSpec::AI_RA3_PLAIN ||
	    src.aiKind == Sage::BinaryAIUpdateSpec::AI_RA3_JET ||
	    src.aiKind == Sage::BinaryAIUpdateSpec::AI_RA3_ANIMAL ||
	    src.aiKind == Sage::BinaryAIUpdateSpec::AI_RA3_HORDE ||
	    src.aiKind == Sage::BinaryAIUpdateSpec::AI_RA3_WANDER ||
	    src.aiKind == Sage::BinaryAIUpdateSpec::AI_RA3_DEPLOY_STYLE ||
	    src.aiKind == Sage::BinaryAIUpdateSpec::AI_RA3_SUPPLY_TRUCK ||
	    src.aiKind == Sage::BinaryAIUpdateSpec::AI_RA3_TRANSPORT_HELI)
	{
		RA3AIUpdateModuleData *ra3ai = static_cast<RA3AIUpdateModuleData *>(md);
		if (src.hasRA3IdleScanDelay)
			ra3ai->m_ra3IdleScanDelay = SageBinaryBinder::iniQuantizeNum(src.ra3IdleScanDelay);
		if (src.hasRA3ReacquireDelay)
			ra3ai->m_ra3ReacquireDelay = SageBinaryBinder::iniQuantizeNum(src.ra3ReacquireDelay);
		if (src.hasRA3StartupDelay)
			ra3ai->m_ra3StartupDelay = SageBinaryBinder::iniQuantizeNum(src.ra3StartupDelay);
		ra3ai->m_ra3OwnIdleScanDelay = SageBinaryBinder::iniQuantizeNum(src.ra3OwnIdleScanDelay);
		ra3ai->m_ra3OwnReacquireDelay = SageBinaryBinder::iniQuantizeNum(src.ra3OwnReacquireDelay);
		ra3ai->m_ra3OwnStartupDelay = SageBinaryBinder::iniQuantizeNum(src.ra3OwnStartupDelay);
		if (src.hasRA3SympathyRange)
			ra3ai->m_ra3SympathyRange = SageBinaryBinder::iniQuantizeNum(src.ra3SympathyRange);
		if (src.hasRA3CanPickDynamicTargets)
			ra3ai->m_ra3CanPickDynamicTargets = src.ra3CanPickDynamicTargets ? TRUE : FALSE;
		if (src.hasRA3CanPickDynamicTargetTypes)
		{
			UnsignedInt bits = 0;
			for (const std::string &tk : src.ra3CanPickDynamicTargetTypes)
			{
				const int idx = indexInList(tk.c_str(), kDynamicTargetTypeNames);
				if (idx >= 0)
					bits |= (1u << idx);
			}
			ra3ai->m_ra3CanPickDynamicTargetType = bits;
		}
		if (src.ra3CanAutoAcquireNonAutoAcquirable)
			ra3ai->m_ra3CanAutoAcquireNonAutoAcquirable = TRUE;
		ra3ai->m_ra3MaxCombineChildren = src.ra3MaxCombineChildren;
		if (src.ra3FirstAIModule)
			ra3ai->m_ra3FirstAIModule = TRUE;
		if (src.ra3RotateToTarget)
			ra3ai->m_ra3RotateToTarget = TRUE;
		if (src.ra3NoChooser)
			ra3ai->m_ra3NoChooser = TRUE;
		if (src.ra3HasWeaponSetActiveSpec)
		{
			ra3ai->m_ra3WeaponSetActiveMask.clear();
			ra3ai->m_ra3WeaponSetActiveWhileBusy = FALSE;
			ra3ai->m_ra3HasWeaponSetActiveSpec = TRUE;
			for (const std::string &tk : src.ra3WeaponSetActiveTokens)
			{
				if (_stricmp(tk.c_str(), "NONE") == 0)
					continue;
				if (_stricmp(tk.c_str(), "TEMPORARILY_BUSY") == 0)
				{
					ra3ai->m_ra3WeaponSetActiveWhileBusy = TRUE;
					continue;
				}
				Int bit = DisabledMaskType::getSingleBitFromName(tk.c_str());
				if (bit < 0)
				{
					const std::string full = "DISABLED_" + tk;
					bit = DisabledMaskType::getSingleBitFromName(full.c_str());
				}
				if (bit >= 0)
					ra3ai->m_ra3WeaponSetActiveMask.set((DisabledType)bit, 1);
			}
		}
		if (src.hasRA3DefaultLocomotorSet)
			ra3ai->m_ra3DefaultLocomotorSet = src.ra3DefaultLocomotorSet;
		if (src.hasRA3CanChaseAttack)
			ra3ai->m_ra3CanChaseAttack = src.ra3CanChaseAttack ? TRUE : FALSE;
		if (src.ra3CheckVisionRange)
			ra3ai->m_ra3CheckVisionRange = TRUE;
		if (src.ra3CanOnlyAttackTargetsInFront)
			ra3ai->m_ra3CanOnlyAttackTargetsInFront = TRUE;
		if (src.hasRA3ComboLocoAttackDistance)
			ra3ai->m_ra3ComboLocoAttackDistance = SageBinaryBinder::iniQuantizeNum(src.ra3ComboLocoAttackDistance);
		if (src.hasRA3StopChaseDistance)
			ra3ai->m_ra3StopChaseDistance = SageBinaryBinder::iniQuantizeNum(src.ra3StopChaseDistance);
		if (!src.ra3CompareList.empty())
			ra3ai->m_ra3CompareList = src.ra3CompareList.c_str();
		for (const auto &vr : src.ra3VisionRules)
		{
			RA3AIUpdateModuleData::RA3VisionRangeRule rule;
			rule.mult = SageBinaryBinder::iniQuantizeNum(vr.first);
			if (!vr.second.empty())
				rule.filter.parseString(vr.second.c_str());
			ra3ai->m_ra3VisionRules.push_back(rule);
		}
	}

	if (src.aiKind == Sage::BinaryAIUpdateSpec::AI_JET)
	{
		JetAIUpdateModuleData *jet = static_cast<JetAIUpdateModuleData *>(md);
		if (src.hasOutOfAmmoDamage)
			jet->m_outOfAmmoDamagePerSecond = SageBinaryBinder::iniQuantizeNum(src.outOfAmmoDamagePct) / 100.0f;
		if (src.hasNeedsRunway)
			jet->m_needsRunway = src.needsRunway ? TRUE : FALSE;
		if (src.hasKeepsParkingSpace)
			jet->m_keepsParkingSpaceWhenAirborne = src.keepsParkingSpaceWhenAirborne ? TRUE : FALSE;
	}
	else if (src.aiKind == Sage::BinaryAIUpdateSpec::AI_RA3_JET)
	{
		RA3JetAIUpdateModuleData *jet = static_cast<RA3JetAIUpdateModuleData *>(md);
		if (src.hasOutOfAmmoDamage)
			jet->m_outOfAmmoDamagePerSecond = SageBinaryBinder::iniQuantizeNum(src.outOfAmmoDamagePct) / 100.0f;
		if (src.hasNeedsRunway)
			jet->m_needsRunway = src.needsRunway ? TRUE : FALSE;
		if (src.hasKeepsParkingSpace)
			jet->m_keepsParkingSpaceWhenAirborne = src.keepsParkingSpaceWhenAirborne ? TRUE : FALSE;
		if (src.hasRA3ParkingOffset)
			jet->m_ra3ParkingOffset = SageBinaryBinder::iniQuantizeNum(src.ra3ParkingOffset);
		if (src.ra3ReturnToBaseWhenVictimDead)
			jet->m_ra3ReturnToBaseWhenVictimDead = TRUE;
		if (src.ra3TransportHelicopter)
			jet->m_ra3TransportHelicopter = TRUE;
		if (src.ra3CirclesForAttack)
			jet->m_ra3CirclesForAttack = TRUE;
	}
	else if (src.aiKind == Sage::BinaryAIUpdateSpec::AI_SUPPLY_TRUCK)
	{
		SupplyTruckAIUpdateModuleData *st = static_cast<SupplyTruckAIUpdateModuleData *>(md);
		if (src.hasMaxBoxes)
			st->m_maxBoxesData = src.maxBoxes;
		if (src.hasCenterDelay)
			st->m_centerDelay = SageBinaryBinder::msToFramesDuration(src.centerDelayMs);
		if (src.hasWarehouseDelay)
			st->m_warehouseDelay = SageBinaryBinder::msToFramesDuration(src.warehouseDelayMs);
		if (src.hasWarehouseScanDistance)
			st->m_warehouseScanDistance = SageBinaryBinder::iniQuantizeNum(src.warehouseScanDistance);
		if (src.ra3StartsGathering)
			st->m_cc3StartsGathering = TRUE;
		if (src.hasCC3HarvestTime)
			st->m_cc3HarvestTime = SageBinaryBinder::msToFramesDuration(src.cc3HarvestTimeMs);
		if (src.hasCC3HarvestNearRange)
			st->m_cc3HarvestNearRange = SageBinaryBinder::iniQuantizeNum(src.cc3HarvestNearRange);
	}
	else if (src.aiKind == Sage::BinaryAIUpdateSpec::AI_RA3_ANIMAL)
	{
		RA3AnimalAIUpdateModuleData *an = static_cast<RA3AnimalAIUpdateModuleData *>(md);
		if (src.hasFleeRadius)
			an->m_fleeRadius = src.fleeRadius;
		if (src.hasFleeDistance)
			an->m_fleeDistance = src.fleeDistance;
		if (src.hasWanderPercentage)
			an->m_wanderPercentage = src.wanderPercentage;
		if (src.hasMinDistance)
			an->m_minDistance = src.minDistance;
		if (src.hasMaxDistance)
			an->m_maxDistance = src.maxDistance;
		if (src.hasAnimalRadius)
			an->m_radius = src.animalRadius;
		if (src.hasFleeTimer)
			an->m_fleeUpdateFrames = SageBinaryBinder::msToFramesDuration(src.fleeTimerMs);
		if (src.hasWanderTimer)
			an->m_wanderUpdateFrames = SageBinaryBinder::msToFramesDuration(src.wanderTimerMs);
		if (src.hasAfraidOfCastles)
			an->m_afraidOfCastles = src.afraidOfCastles ? TRUE : FALSE;
		if (src.hasInitialFleeBlindlyRadius)
			an->m_initialFleeBlindlyRadius = SageBinaryBinder::iniQuantizeNum(src.initialFleeBlindlyRadius);
	}
	else if (src.aiKind == Sage::BinaryAIUpdateSpec::AI_RA3_WANDER)
	{
		RA3WanderAIUpdateModuleData *wn = static_cast<RA3WanderAIUpdateModuleData *>(md);
		wn->m_entryCondition.clear();
		for (const std::string &f : src.wanderEntryConditions)
		{
			if (_stricmp(f.c_str(), "NONE") == 0)
				continue;
			const Int bit = ModelConditionFlags::getSingleBitFromName(f.c_str());
			if (bit >= 0)
				wn->m_entryCondition.set((ModelConditionFlagType)bit);
		}
		wn->m_wanderDistance = src.wanderDistance;
		wn->m_attackAll = src.wanderAttackAll ? TRUE : FALSE;
		wn->m_selectable = src.wanderSelectable ? TRUE : FALSE;
	}
	else if (src.aiKind == Sage::BinaryAIUpdateSpec::AI_RA3_DEPLOY_STYLE)
	{
		RA3DeployStyleAIUpdateModuleData *ds = static_cast<RA3DeployStyleAIUpdateModuleData *>(md);
		ds->m_unpackTime = SageBinaryBinder::iniQuantizeNum(src.deployUnpackTimeSec);
		ds->m_packTime = SageBinaryBinder::iniQuantizeNum(src.deployPackTimeSec);
		ds->m_cannotUndeploy = src.deployCannotUndeploy ? TRUE : FALSE;
	}
	else if (src.aiKind == Sage::BinaryAIUpdateSpec::AI_RA3_SUPPLY_TRUCK)
	{
		RA3SupplyTruckAIUpdateModuleData *st = static_cast<RA3SupplyTruckAIUpdateModuleData *>(md);
		if (src.hasMaxBoxes)
			st->m_maxBoxes = src.maxBoxes;
		st->m_supplyCenterActionDelay = SageBinaryBinder::iniQuantizeNum(src.supplyCenterActionDelaySec);
		if (src.hasWarehouseScanDistance)
			st->m_supplyWarehouseScanDistance = SageBinaryBinder::iniQuantizeNum(src.warehouseScanDistance);
		st->m_harvestActivationRange = SageBinaryBinder::iniQuantizeNum(src.harvestActivationRange);
		st->m_harvestPreparationTime = SageBinaryBinder::iniQuantizeNum(src.harvestPreparationTimeSec);
		st->m_harvestActionTime = SageBinaryBinder::iniQuantizeNum(src.harvestActionTimeSec);
		st->m_harvestsFromRearEnd = src.harvestsFromRearEnd ? TRUE : FALSE;
		if (src.hasCanPathThroughUnits)
			st->m_canPathThroughUnitsWhileHarvesting = src.canPathThroughUnitsWhileHarvesting ? TRUE : FALSE;
	}
	else if (src.aiKind == Sage::BinaryAIUpdateSpec::AI_RA3_TRANSPORT_HELI)
	{
		RA3TransportHelicopterAIUpdateModuleData *th = static_cast<RA3TransportHelicopterAIUpdateModuleData *>(md);
		th->m_flyOffMapOnUnload = src.flyOffMapOnUnload ? TRUE : FALSE;
		th->m_flyOffMap = src.flyOffMap;
		th->m_delay = SageBinaryBinder::iniQuantizeNum(src.transportHeliDelaySec);
	}
}

void bindUpgradeFamilyData(const Sage::BinaryUpgradeModuleSpec &src, const std::string &className, ModuleData *md)
{
	if (src.subKind == Sage::BinaryUpgradeModuleSpec::UPG_RA3_TECH_RECEIVER)
	{
		RA3TechUpgradeReceiverModuleData *rc = static_cast<RA3TechUpgradeReceiverModuleData *>(md);
		if (!src.receiverUpgrade.empty())
			rc->m_upgrade = src.receiverUpgrade.c_str();
		rc->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
		rc->m_rectangular = src.rectangular ? TRUE : FALSE;
		if (!src.fxLineBoneName.empty())
			rc->m_fxLineBoneName = src.fxLineBoneName.c_str();
		if (!src.radarDrawModule.empty())
			rc->m_radarDrawModule = src.radarDrawModule.c_str();
		if (src.hasRadarRotateSpeed)
			rc->m_radarRotateSpeed = src.radarRotateSpeed;
		if (src.hasRadarRotateOffset)
			rc->m_radarRotateOffset = src.radarRotateOffset;
		assignAsciiVec(src.objectsOrSources, rc->m_sources);
		return;
	}
	if (src.subKind == Sage::BinaryUpgradeModuleSpec::UPG_RA3_SUB_OBJECTS)
	{
		RA3SubObjectsUpgradeModuleData *so = static_cast<RA3SubObjectsUpgradeModuleData *>(md);
		bindRA3UpgradeMuxData(src.mux, so->m_upgradeMuxData);
		for (const auto &ns : src.ra3SubObjNuggets)
		{
			RA3SubObjectsUpgradeModuleData::Nugget n;
			if (!ns.upgradeName.empty()) n.upgradeName = ns.upgradeName.c_str();
			n.hideOnRemove = ns.hideOnRemove ? TRUE : FALSE;
			n.unhideOnRemove = ns.unhideOnRemove ? TRUE : FALSE;
			for (const std::string &s : ns.showNames) n.showNames.push_back(AsciiString(s.c_str()));
			for (const std::string &s : ns.hideNames) n.hideNames.push_back(AsciiString(s.c_str()));
			bindRA3CustomAnim(ns.customAnim, ns.customAnimFrames, n.customAnim);
			so->m_nuggets.push_back(std::move(n));
		}
		return;
	}

	if (src.subKind == Sage::BinaryUpgradeModuleSpec::UPG_UNPAUSE_SPECIAL_POWER &&
	    (className == "RA3UnpauseSpecialPowerUpgrade" || className == "CC3UnpauseSpecialPowerUpgrade"))
	{
		RA3UnpauseSpecialPowerUpgradeModuleData *u = static_cast<RA3UnpauseSpecialPowerUpgradeModuleData *>(md);
		bindRA3UpgradeMuxData(src.mux, u->m_upgradeMuxData);
		u->m_specialPower = findRA3SpecialPowerForBind(src.specialPowerName);
		u->m_obeyRecharge = src.obeyRecharge ? TRUE : FALSE;
		return;
	}

	if (src.subKind == Sage::BinaryUpgradeModuleSpec::UPG_CC3_BANNER_CARRIER)
	{
		CC3BannerCarrierUpgradeModuleData *u = static_cast<CC3BannerCarrierUpgradeModuleData *>(md);
		bindRA3UpgradeMuxData(src.mux, u->m_upgradeMuxData);
		return;
	}

	if (className.compare(0, 3, "RA3") == 0 || className.compare(0, 3, "CC3") == 0)
	{
		RA3UpgradeModuleData *up = static_cast<RA3UpgradeModuleData *>(md);
		bindRA3UpgradeMuxData(src.mux, up->m_upgradeMuxData);

		switch (src.subKind)
		{
		case Sage::BinaryUpgradeModuleSpec::UPG_POWER_PLANT:
			break;
		case Sage::BinaryUpgradeModuleSpec::UPG_RA3_MODEL_CONDITION:
		{
			RA3ModelConditionUpgradeModuleData *mc = static_cast<RA3ModelConditionUpgradeModuleData *>(md);
			for (const std::string &f : src.addConditionFlags)
			{
				const Int bit = ModelConditionFlags::getSingleBitFromName(f.c_str());
				if (bit >= 0) mc->m_addFlags.set((ModelConditionFlagType)bit);
			}
			for (const std::string &f : src.removeConditionFlags)
			{
				const Int bit = ModelConditionFlags::getSingleBitFromName(f.c_str());
				if (bit >= 0) mc->m_removeFlags.set((ModelConditionFlagType)bit);
			}
			break;
		}
		case Sage::BinaryUpgradeModuleSpec::UPG_COMMAND_SET:
		{
			RA3CommandSetUpgradeModuleData *cs = static_cast<RA3CommandSetUpgradeModuleData *>(md);
			if (!src.newCommandSet.empty())
				cs->m_newCommandSet = src.newCommandSet.c_str();
			break;
		}
		case Sage::BinaryUpgradeModuleSpec::UPG_OBJECT_CREATION:
		{
			RA3ObjectCreationUpgradeModuleData *oc = static_cast<RA3ObjectCreationUpgradeModuleData *>(md);
			if (!src.upgradeObjectOCL.empty() && TheRA3ObjectCreationListStore)
				oc->m_ocl = TheRA3ObjectCreationListStore->findObjectCreationList(src.upgradeObjectOCL.c_str());
			break;
		}
		case Sage::BinaryUpgradeModuleSpec::UPG_ARMOR:
		{
			RA3ArmorUpgradeModuleData *au = static_cast<RA3ArmorUpgradeModuleData *>(md);
			if (!src.armorSetFlag.empty())
			{
				const Int bit = RA3ArmorTemplateSet::flagFromName(src.armorSetFlag.c_str());
				if (bit > 0)
					au->m_armorSetFlag = (RA3ArmorSetType)bit;
			}
			au->m_killArmorUpgrade = src.killArmorUpgrade ? TRUE : FALSE;
			au->m_ignoreArmorUpgrade = src.ignoreArmorUpgrade ? TRUE : FALSE;
			break;
		}
		case Sage::BinaryUpgradeModuleSpec::UPG_RA3_STATUS_BITS:
		{
			RA3StatusBitsUpgradeModuleData *sb = static_cast<RA3StatusBitsUpgradeModuleData *>(md);
			assignAsciiVec(src.statusToSet, sb->m_statusToSet);
			assignAsciiVec(src.statusToClear, sb->m_statusToClear);
			sb->m_applyToContained = src.applyToContained ? TRUE : FALSE;
			break;
		}
		case Sage::BinaryUpgradeModuleSpec::UPG_RA3_LEVEL_UP:
		{
			RA3LevelUpUpgradeModuleData *lu = static_cast<RA3LevelUpUpgradeModuleData *>(md);
			lu->m_levelsToGain = src.levelsToGain;
			lu->m_levelCap = src.levelCap;
			break;
		}
		case Sage::BinaryUpgradeModuleSpec::UPG_RA3_ATTRIBUTE_MODIFIER:
		{
			RA3AttributeModifierUpgradeModuleData *am = static_cast<RA3AttributeModifierUpgradeModuleData *>(md);
			if (!src.attributeModifier.empty())
				am->m_attributeModifier = src.attributeModifier.c_str();
			break;
		}
		case Sage::BinaryUpgradeModuleSpec::UPG_RA3_TECH:
		{
			RA3TechUpgradeModuleData *tu = static_cast<RA3TechUpgradeModuleData *>(md);
			tu->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
			tu->m_rectangular = src.rectangular ? TRUE : FALSE;
			if (!src.fxLineBoneName.empty())
				tu->m_fxLineBoneName = src.fxLineBoneName.c_str();
			assignAsciiVec(src.objectsOrSources, tu->m_objects);
			break;
		}
		case Sage::BinaryUpgradeModuleSpec::UPG_RA3_AUDIO_LOOP:
		{
			RA3AudioLoopUpgradeModuleData *al = static_cast<RA3AudioLoopUpgradeModuleData *>(md);
			if (!src.soundToPlay.empty())
				al->m_soundToPlay = src.soundToPlay.c_str();
			al->m_killAfterMS = src.killAfterMS;
			al->m_killOnDeath = src.killOnDeath ? TRUE : FALSE;
			break;
		}
		case Sage::BinaryUpgradeModuleSpec::UPG_RA3_LOCOMOTOR_SET:
		{
			RA3LocomotorSetUpgradeModuleData *ls = static_cast<RA3LocomotorSetUpgradeModuleData *>(md);
			ls->m_killLocomotorUpgrade = src.killLocomotorUpgrade ? TRUE : FALSE;
			break;
		}
		case Sage::BinaryUpgradeModuleSpec::UPG_RA3_STEALTH:
			break;
		case Sage::BinaryUpgradeModuleSpec::UPG_RA3_REPLACE_SELF:
		{
			RA3ReplaceSelfUpgradeModuleData *rs = static_cast<RA3ReplaceSelfUpgradeModuleData *>(md);
			assignAsciiVec(src.replaceTemplates, rs->m_replaceWith);
			rs->m_unpackTime = SageBinaryBinder::iniQuantizeNum(src.replaceUnpackTimeSec);
			rs->m_ignoreTerrain = src.replaceIgnoreTerrain ? TRUE : FALSE;
			rs->m_copyUpgrades = src.replaceCopyUpgrades ? TRUE : FALSE;
			rs->m_busyDuringUnpack = src.replaceBusyDuringUnpack ? TRUE : FALSE;
			rs->m_checkRoom = src.replaceCheckRoom ? TRUE : FALSE;
			break;
		}
		case Sage::BinaryUpgradeModuleSpec::UPG_RA3_REMOVE_UPGRADE:
		{
			RA3RemoveUpgradeUpgradeModuleData *rm = static_cast<RA3RemoveUpgradeUpgradeModuleData *>(md);
			assignAsciiVec(src.upgradesToRemove, rm->m_remove);
			rm->m_fromAllPlayerObjects = src.removeFromAllPlayerObjects ? TRUE : FALSE;
			break;
		}
		default:
			break;
		}
		return;
	}

	UpgradeModuleData *up = static_cast<UpgradeModuleData *>(md);
	bindZHUpgradeMuxData(src.mux, up->m_upgradeMuxData);

	switch (src.subKind)
	{
	case Sage::BinaryUpgradeModuleSpec::UPG_POWER_PLANT:
		break;
	case Sage::BinaryUpgradeModuleSpec::UPG_SUB_OBJECTS:
	{
		SubObjectsUpgradeModuleData *so = static_cast<SubObjectsUpgradeModuleData *>(md);
		for (const std::string &s : src.showSubObjects)
			so->m_showSubObjectNames.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.hideSubObjects)
			so->m_hideSubObjectNames.push_back(AsciiString(s.c_str()));
		break;
	}
	case Sage::BinaryUpgradeModuleSpec::UPG_MODEL_CONDITION:
	{
		ModelConditionUpgradeModuleData *mc = static_cast<ModelConditionUpgradeModuleData *>(md);
		if (!src.conditionFlag.empty())
		{
			const Int bit = ModelConditionFlags::getSingleBitFromName(src.conditionFlag.c_str());
			if (bit >= 0)
				mc->m_conditionFlag = (ModelConditionFlagType)bit;
		}
		break;
	}
	case Sage::BinaryUpgradeModuleSpec::UPG_COMMAND_SET:
	{
		CommandSetUpgradeModuleData *cs = static_cast<CommandSetUpgradeModuleData *>(md);
		if (!src.newCommandSet.empty())
			cs->m_newCommandSet = src.newCommandSet.c_str();
		break;
	}
	case Sage::BinaryUpgradeModuleSpec::UPG_OBJECT_CREATION:
	{
		ObjectCreationUpgradeModuleData *oc = static_cast<ObjectCreationUpgradeModuleData *>(md);
		if (!src.upgradeObjectOCL.empty() && TheObjectCreationListStore)
			oc->m_ocl = TheObjectCreationListStore->findObjectCreationList(src.upgradeObjectOCL.c_str());
		break;
	}
	case Sage::BinaryUpgradeModuleSpec::UPG_UNPAUSE_SPECIAL_POWER:
	{
		UnpauseSpecialPowerUpgradeModuleData *usp = static_cast<UnpauseSpecialPowerUpgradeModuleData *>(md);
		if (!src.specialPowerName.empty() && TheSpecialPowerStore)
			usp->m_specialPower = TheSpecialPowerStore->findSpecialPowerTemplate(AsciiString(src.specialPowerName.c_str()));
		break;
	}
	case Sage::BinaryUpgradeModuleSpec::UPG_ARMOR:
	{
		ArmorUpgradeModuleData *au = static_cast<ArmorUpgradeModuleData *>(md);
		if (!src.armorSetFlag.empty())
		{
			const Int bit = ArmorSetFlags::getSingleBitFromName(src.armorSetFlag.c_str());
			if (bit >= 0)
				au->m_armorSetFlag = (ArmorSetType)bit;
		}
		break;
	}
	default:
		break;
	}
}

void bindAudioEventFromName(const std::string &name, AudioEventRTS &ev)
{
	if (name.empty())
		return;
	if (_stricmp(name.c_str(), "NoSound") == 0)
		ev.setEventName(AsciiString::TheEmptyString);
	else
		ev.setEventName(AsciiString(name.c_str()));
	if (TheAudio)
		TheAudio->getInfoForAudioEvent(&ev);
}

template <typename BitFlagsT>
void bindBitFlagsTokens(const std::vector<std::string> &tokens, BitFlagsT &dst)
{
	bool foundNormal = false;
	for (const std::string &tk : tokens)
	{
		if (_stricmp(tk.c_str(), "NONE") == 0)
		{
			dst.clear();
			break;
		}
		if (!tk.empty() && tk[0] == '+')
		{
			const Int bit = BitFlagsT::getSingleBitFromName(tk.c_str() + 1);
			if (bit >= 0)
				dst.set(bit, 1);
		}
		else if (!tk.empty() && tk[0] == '-')
		{
			const Int bit = BitFlagsT::getSingleBitFromName(tk.c_str() + 1);
			if (bit >= 0)
				dst.set(bit, 0);
		}
		else
		{
			if (!foundNormal)
			{
				dst.clear();
				foundNormal = true;
			}
			const Int bit = BitFlagsT::getSingleBitFromName(tk.c_str());
			if (bit >= 0)
				dst.set(bit, 1);
		}
	}
}

DamageTypeFlags parseDamageTypeFlagsSpec(const std::string &spec)
{
	DamageTypeFlags flags = DAMAGE_TYPE_FLAGS_ALL;
	size_t p = 0;
	while (p < spec.size())
	{
		while (p < spec.size() && spec[p] == ' ')
			++p;
		size_t e = p;
		while (e < spec.size() && spec[e] != ' ')
			++e;
		if (e > p)
		{
			const std::string tok = spec.substr(p, e - p);
			if (_stricmp(tok.c_str(), "ALL") == 0)
				flags = DAMAGE_TYPE_FLAGS_ALL;
			else if (_stricmp(tok.c_str(), "NONE") == 0)
				flags = DAMAGE_TYPE_FLAGS_NONE;
			else if (tok[0] == '+')
			{
				const int dt = indexInList(tok.c_str() + 1, DamageTypeFlags::getBitNames());
				if (dt >= 0)
					flags = setDamageTypeFlag(flags, (DamageType)dt);
			}
			else if (tok[0] == '-')
			{
				const int dt = indexInList(tok.c_str() + 1, DamageTypeFlags::getBitNames());
				if (dt >= 0)
					flags = clearDamageTypeFlag(flags, (DamageType)dt);
			}
		}
		p = e;
	}
	return flags;
}

void bindContainFamilyData(const Sage::BinaryContainFamilySpec &src, const std::string &className, ModuleData *md)
{
	if (src.subKind == Sage::BinaryContainFamilySpec::CNT_CC3_HORDE ||
	    src.subKind == Sage::BinaryContainFamilySpec::CNT_RA3_HORDE)
	{
		RA3HordeContainModuleData *hc = static_cast<RA3HordeContainModuleData *>(md);
		for (const auto &m : src.hordeMembers)
		{
			RA3HordeContainModuleData::Member em;
			em.thing = m.thing.c_str();
			em.count = m.count;
			hc->m_members.push_back(std::move(em));
		}
		for (const auto &r : src.hordeRanks)
		{
			RA3HordeContainModuleData::Rank er;
			er.id = r.id;
			er.thing = r.thing.c_str();
			for (const auto &pl : r.places)
			{
				Coord2D c;
				c.x = SageBinaryBinder::iniQuantizeNum(pl.first);
				c.y = SageBinaryBinder::iniQuantizeNum(pl.second);
				er.places.push_back(c);
			}
			hc->m_ranks.push_back(std::move(er));
		}
		for (int rr : src.hordeReleaseRanks)
			hc->m_releaseRanks.push_back(rr);
		if (src.hasSlowHordeMovement)
			hc->m_slowHordeMovement = src.slowHordeMovement ? TRUE : FALSE;
		if (src.hasFrontAngle)
			hc->m_frontAngle = SageBinaryBinder::iniQuantizeNum(src.hordeFrontAngle);
		if (src.hasFlankedDelay)
			hc->m_flankedDelaySeconds = SageBinaryBinder::iniQuantizeNum(src.hordeFlankedDelaySec);
		if (src.hasFlankedDuration)
			hc->m_flankedDurationSeconds = SageBinaryBinder::iniQuantizeNum(src.hordeFlankedDurationSec);
		if (src.hordeLeash >= 0.0f)
			hc->m_leashDistance = SageBinaryBinder::iniQuantizeNum(src.hordeLeash);
		hc->m_minimumHordeSize = src.hordeMinimumSize;
		if (!src.hordeFormation.empty())
			hc->m_formation = src.hordeFormation.c_str();
		assignAsciiVec(src.hordeBannerCarriersAllowed, hc->m_bannerCarriersAllowed);
		for (const auto &bp : src.hordeBannerPositions)
		{
			RA3HordeContainModuleData::BannerCarrierPos dstBp;
			dstBp.unitType = bp.unitType.c_str();
			dstBp.pos.x = SageBinaryBinder::iniQuantizeNum(bp.x);
			dstBp.pos.y = SageBinaryBinder::iniQuantizeNum(bp.y);
			hc->m_bannerCarrierPositions.push_back(std::move(dstBp));
		}
		for (const auto &mts : src.hordeMemberTemplateStatuses)
		{
			RA3HordeContainModuleData::MemberTemplateStatus dstMts;
			dstMts.thing = mts.first.c_str();
			dstMts.status = mts.second.c_str();
			hc->m_memberTemplateStatuses.push_back(std::move(dstMts));
		}
		hc->m_spawnBannerCarrierImmediately = src.spawnBannerCarrierImmediately ? TRUE : FALSE;
		hc->m_bannerCarrierByUpgradeOnly = src.bannerCarrierByUpgradeOnly ? TRUE : FALSE;
		if (src.hordeMaxSlots > 0)
			hc->m_maxSlots = src.hordeMaxSlots;
		hc->m_destroyHordeOnBannerDeath = src.hordeDestroyOnBannerDeath ? TRUE : FALSE;
		hc->m_followTheLeader = src.hordeFollowTheLeader ? TRUE : FALSE;
		hc->m_exitBannerCarrierWithHorde = src.hordeExitBannerWithHorde ? TRUE : FALSE;
		for (const auto &od : src.hordeOnDeathBehaviors)
		{
			KWHordeOnDeathBehaviorSpec spec;
			assignAsciiVec(od.requiredStatuses, spec.m_requiredStatus);
			assignAsciiVec(od.ocls, spec.m_oclNames);
			hc->m_onDeathBehaviors.push_back(std::move(spec));
		}
		if (src.hasHordeWiggle)
		{
			hc->m_wiggleSpec.m_wiggleAmplitude = SageBinaryBinder::iniQuantizeNum(src.hordeWiggleAmp);
			hc->m_wiggleSpec.m_wiggleFrequency = SageBinaryBinder::iniQuantizeNum(src.hordeWiggleFreq);
			hc->m_wiggleSpec.m_wiggleIdleAmplitude = SageBinaryBinder::iniQuantizeNum(src.hordeWiggleIdleAmp);
			hc->m_wiggleSpec.m_wiggleIdleFrequency = SageBinaryBinder::iniQuantizeNum(src.hordeWiggleIdleFreq);
			hc->m_wiggleSpec.m_enabled = TRUE;
		}
		return;
	}

	const bool isRA3Contain =
		className == "RA3OpenContain" ||
		className == "RA3TransportContain" ||
		className == "RA3HordeTransportContain" ||
		className == "CC3HordeTransportContain" ||
		className == "RA3GarrisonContain" ||
		className == "RA3HordeGarrisonContain" ||
		className == "CC3HordeGarrisonContain" ||
		className == "RA3HealContain" ||
		className == "CC3HealContain" ||
		className == "RA3TunnelContain" ||
		className == "CC3TunnelContain" ||
		className == "RA3TunnelTeleportContain" ||
		className == "CC3TunnelTeleportContain" ||
		className == "RA3ContestableGarrisonContain" ||
		className == "RA3EngineerContain" ||
		className == "RA3InfiltratorContain" ||
		className == "RA3SlaughterHordeContain";

	if (isRA3Contain)
	{
		RA3OpenContainModuleData *oc = static_cast<RA3OpenContainModuleData *>(md);
		oc->m_killPassengersOnDeath = src.killPassengersOnDeath ? TRUE : FALSE;
		if (src.hasContainMax)
			oc->m_containMax = src.containMax;
		if (!src.enterSound.empty())
			bindAudioEventFromName(src.enterSound, oc->m_enterSound);
		if (!src.exitSound.empty())
			bindAudioEventFromName(src.exitSound, oc->m_exitSound);
		if (src.hasDamagePercentToUnits)
			oc->m_damagePercentageToUnits = SageBinaryBinder::iniQuantizeNum(src.damagePercentToUnitsPct) / 100.0f;
		if (src.hasBurnedDeathToUnits)
			oc->m_isBurnedDeathToUnits = src.burnedDeathToUnits ? TRUE : FALSE;
		if (src.hasAllowInsideKindOf)
			bindBitFlagsTokens(src.allowInsideKindOf, oc->m_allowInsideKindOf);
		if (src.hasForbidInsideKindOf)
			bindBitFlagsTokens(src.forbidInsideKindOf, oc->m_forbidInsideKindOf);
		if (src.hasPassengersAllowedToFire)
			oc->m_passengersAllowedToFire = src.passengersAllowedToFire ? TRUE : FALSE;
		if (src.hasPassengersInTurret)
			oc->m_passengersInTurret = src.passengersInTurret ? TRUE : FALSE;
		if (src.hasNumberOfExitPaths)
			oc->m_numberOfExitPaths = src.numberOfExitPaths;
		if (src.hasDoorOpenTime)
			oc->m_doorOpenTime = SageBinaryBinder::msToFramesDuration(src.doorOpenTimeMs);
		if (src.hasWeaponBonusPassed)
			oc->m_weaponBonusPassedToPassengers = src.weaponBonusPassedToPassengers ? TRUE : FALSE;
		if (src.hasAllowAlliesInside)
			oc->m_allowAlliesInside = src.allowAlliesInside ? TRUE : FALSE;
		if (src.hasAllowEnemiesInside)
			oc->m_allowEnemiesInside = src.allowEnemiesInside ? TRUE : FALSE;
		if (src.hasAllowNeutralInside)
			oc->m_allowNeutralInside = src.allowNeutralInside ? TRUE : FALSE;
		if (src.hasAllowOwnPlayerInside)
			oc->m_allowOwnPlayerInside = src.allowOwnPlayerInside ? TRUE : FALSE;
		if (!src.passengerFilter.empty())
			oc->m_passengerFilter.parseString(src.passengerFilter.c_str());
		if (!src.firePointBone.empty())
			oc->m_firePointBone = src.firePointBone.c_str();
		for (const auto &puSpec : src.passengerUpgrades)
		{
			RA3OpenContainModuleData::PassengerUpgrade pu;
			pu.upgrade = puSpec.first.c_str();
			if (!puSpec.second.empty())
				pu.filter.parseString(puSpec.second.c_str());
			oc->m_passengerUpgrades.push_back(std::move(pu));
		}
		if (!src.ra3StatusWhileContaining.empty())
			assignAsciiVec(src.ra3StatusWhileContaining, oc->m_statusWhileContaining);
		if (!src.ra3StatusOfContained.empty())
		{
			oc->setStatusOfContained();
			for (const std::string &name : src.ra3StatusOfContained)
				oc->addStatusOfContained(name.c_str());
		}
		if (src.hasRA3PassDisabilityToRiders)
			oc->m_passDisabilityToRiders = src.ra3PassDisabilityToRiders ? TRUE : FALSE;
		if (src.hasRA3IgnoreDisabledBits)
			bindBitFlagsTokens(src.ra3IgnoreDisabledBits, oc->m_ignoreDisabledForRiders);
		if (src.hasRA3ShowPips)
			oc->m_showPips = src.ra3ShowPips ? TRUE : FALSE;
		for (const auto &seats : src.ra3PassengerData)
			oc->addSeats(seats.bone.c_str(), seats.most, seats.filter.c_str());
		if (!src.ra3SlingBone.empty())
			oc->m_slingBone.set(src.ra3SlingBone.c_str());
		if (src.ra3SlingMax > 0)
			oc->m_slingMax = src.ra3SlingMax;
		if (!src.ra3SlingFilter.empty())
			oc->m_slingFilter.parseString(src.ra3SlingFilter.c_str());
		if (src.hasDieMux)
			bindRA3DieMuxData(src.dieMux, oc->m_dieMuxData);
		if (!src.kwModelConditionsNotEmpty.empty())
			bindBitFlagsTokens(src.kwModelConditionsNotEmpty, oc->m_kwModelConditionsNotEmpty);
		for (const auto &ue : src.kwUpgradeOnContain)
		{
			KWUpgradeContainerOnContainSpec spec;
			spec.m_id = ue.id.c_str();
			assignAsciiVec(ue.upgrades, spec.m_upgradeNames);
			for (const std::string &fstr : ue.unitFilters)
			{
				WeaponObjectFilter wf;
				wf.parseString(fstr.c_str());
				if (wf.isSet())
					spec.m_unitFilters.push_back(std::move(wf));
			}
			oc->m_kwUpgradeOnContain.push_back(std::move(spec));
		}
		if (src.hasKWOpenOverride)
		{
			oc->m_kwOpenContainOverride.m_upgradeTriggeredBy = src.kwOpenOverrideUpgrade.c_str();
			assignAsciiVec(src.kwOpenOverrideStatuses, oc->m_kwOpenContainOverride.m_statusOfContained);
			oc->m_kwOpenContainOverride.m_hasOverride = TRUE;
		}

		if (className == "RA3TransportContain" || className == "RA3HordeTransportContain" || className == "CC3HordeTransportContain")
		{
			RA3TransportContainModuleData *tc = static_cast<RA3TransportContainModuleData *>(md);
			if (src.hasSlots) tc->m_slotCapacity = src.slots;
			if (src.hasScatterNearbyOnExit) tc->m_scatterNearbyOnExit = src.scatterNearbyOnExit ? TRUE : FALSE;
			if (src.hasOrientLikeContainerOnExit) tc->m_orientLikeContainerOnExit = src.orientLikeContainerOnExit ? TRUE : FALSE;
			if (src.hasResetMoodCheckTimeOnExit) tc->m_resetMoodCheckTimeOnExit = src.resetMoodCheckTimeOnExit ? TRUE : FALSE;
			if (src.hasDestroyRidersNotFree) tc->m_destroyRidersWhoAreNotFreeToExit = src.destroyRidersNotFree ? TRUE : FALSE;
			if (!src.exitBone.empty()) tc->m_exitBone = src.exitBone.c_str();
			if (!src.initialPayloadName.empty())
			{
				tc->m_initialPayload.name.set(src.initialPayloadName.c_str());
				tc->m_initialPayload.count = src.initialPayloadCount;
			}
			if (src.hasHealthRegen) tc->m_healthRegen = SageBinaryBinder::iniQuantizeNum(src.healthRegenPctPerSec);
			if (src.hasExitDelay) tc->m_exitDelay = SageBinaryBinder::msToFramesDuration(src.exitDelayMs);
			tc->m_extendedExitChecks = src.ra3ExtendedExitChecks ? TRUE : FALSE;
			for (const std::pair<std::string, int> &payload : src.ra3InitialPayloads)
			{
				tc->m_payloads.emplace_back();
				tc->m_payloads.back().name.set(payload.first.c_str());
				tc->m_payloads.back().count = payload.second;
			}
			if (!src.kwTransportOverrideUpgrade.empty() && src.kwTransportAdditionalSlots != 0)
			{
				tc->m_kwTransportOverride.m_upgradeTriggeredBy = src.kwTransportOverrideUpgrade.c_str();
				tc->m_kwTransportOverride.m_additionalSlots = src.kwTransportAdditionalSlots;
			}
			return;
		}
		if (className == "RA3TunnelContain" || className == "CC3TunnelContain" ||
		    className == "RA3TunnelTeleportContain" || className == "CC3TunnelTeleportContain")
		{
			RA3TunnelContainModuleData *tuc = static_cast<RA3TunnelContainModuleData *>(md);
			if (src.hasExitOffset)
			{
				tuc->m_exitOffset.x = SageBinaryBinder::iniQuantizeNum(src.exitOffsetX);
				tuc->m_exitOffset.y = SageBinaryBinder::iniQuantizeNum(src.exitOffsetY);
				tuc->m_exitOffset.z = SageBinaryBinder::iniQuantizeNum(src.exitOffsetZ);
			}
			if (src.hasEntryPosition)
			{
				tuc->m_entryPosition.x = SageBinaryBinder::iniQuantizeNum(src.entryX);
				tuc->m_entryPosition.y = SageBinaryBinder::iniQuantizeNum(src.entryY);
				tuc->m_entryPosition.z = SageBinaryBinder::iniQuantizeNum(src.entryZ);
			}
			tuc->m_exitDelay = src.exitDelayFrames;
			tuc->m_deleteRemoved = src.deleteRemoved ? TRUE : FALSE;
			tuc->m_masterObject = src.tunnelMasterObject.c_str();
			return;
		}
		if (className == "RA3GarrisonContain" || className == "RA3ContestableGarrisonContain" ||
		    className == "RA3HordeGarrisonContain" || className == "CC3HordeGarrisonContain" ||
		    className == "RA3HealContain" || className == "CC3HealContain")
		{
			RA3GarrisonContainModuleData *gc = static_cast<RA3GarrisonContainModuleData *>(md);
			if (src.hasMobileGarrison) gc->m_mobileGarrison = src.mobileGarrison ? TRUE : FALSE;
			if (!src.initialRosterName.empty())
			{
				gc->m_initialRoster.templateName.set(src.initialRosterName.c_str());
				gc->m_initialRoster.count = src.initialRosterCount;
			}
			if (src.hasImmuneToClearBuilding) gc->m_immuneToClearBuildingAttacks = src.immuneToClearBuilding ? TRUE : FALSE;
			if (src.hasPassengersHoldFire) gc->m_passengersHoldFire = src.passengersHoldFire ? TRUE : FALSE;
			if (className == "RA3HordeGarrisonContain" || className == "CC3HordeGarrisonContain" ||
			    className == "RA3HealContain" || className == "CC3HealContain")
			{
				RA3HordeGarrisonContainModuleData *hg = static_cast<RA3HordeGarrisonContainModuleData *>(md);
				if (src.hasExitOffset)
				{
					hg->m_exitOffset.x = SageBinaryBinder::iniQuantizeNum(src.exitOffsetX);
					hg->m_exitOffset.y = SageBinaryBinder::iniQuantizeNum(src.exitOffsetY);
					hg->m_exitOffset.z = SageBinaryBinder::iniQuantizeNum(src.exitOffsetZ);
				}
				if (src.hasEntryPosition)
				{
					hg->m_entryPosition.x = SageBinaryBinder::iniQuantizeNum(src.entryX);
					hg->m_entryPosition.y = SageBinaryBinder::iniQuantizeNum(src.entryY);
					hg->m_entryPosition.z = SageBinaryBinder::iniQuantizeNum(src.entryZ);
				}
				hg->m_exitDelay = src.exitDelayFrames;
				if (className == "RA3HealContain" || className == "CC3HealContain")
				{
					RA3HealContainModuleData *hc = static_cast<RA3HealContainModuleData *>(md);
					if (src.hasTimeForFullHealSec)
						hc->m_timeForFullHealSeconds = SageBinaryBinder::iniQuantizeNum(src.timeForFullHealSec);
				}
			}
			if (className == "RA3ContestableGarrisonContain")
			{
				RA3ContestableGarrisonContainModuleData *cgc = static_cast<RA3ContestableGarrisonContainModuleData *>(md);
				if (!src.ra3RequiredClearingStatus.empty()) assignAsciiVec(src.ra3RequiredClearingStatus, cgc->m_requiredClearingStatus);
				if (!src.ra3ForbiddenContainerStatus.empty()) assignAsciiVec(src.ra3ForbiddenContainerStatus, cgc->m_forbiddenContainerStatus);
				if (src.hasRA3EjectSpeed) cgc->m_ejectSpeed = SageBinaryBinder::iniQuantizeNum(src.ra3EjectSpeed);
			}
			return;
		}
		if (src.subKind == Sage::BinaryContainFamilySpec::CNT_RA3_ENGINEER)
		{
			RA3EngineerContainModuleData *ec = static_cast<RA3EngineerContainModuleData *>(md);
			if (!src.fxForCapture.empty() && TheSageFXListStore) ec->m_fxForCapture = TheSageFXListStore->findFXList(src.fxForCapture.c_str());
			if (!src.fxForRepair.empty() && TheSageFXListStore) ec->m_fxForRepair = TheSageFXListStore->findFXList(src.fxForRepair.c_str());
			if (!src.evaForCapture.empty()) ec->m_evaForCapture = src.evaForCapture.c_str();
			if (!src.evaForRepair.empty()) ec->m_evaForRepair = src.evaForRepair.c_str();
			if (!src.captureStatus.empty()) assignAsciiVec(src.captureStatus, ec->m_captureStatus);
			return;
		}
		if (src.subKind == Sage::BinaryContainFamilySpec::CNT_RA3_INFILTRATOR)
		{
			static const char *const kInfiltrateEffectNames[] = {
				"RADAR_FREEZE", "DISABLE", "STEAL_MONEY", "VISION", "ENERGY", "RESET",
				"VISION_UNITS", "PARALYZE", "KILL", nullptr
			};
			RA3InfiltratorContainModuleData *ic = static_cast<RA3InfiltratorContainModuleData *>(md);
			if (!src.infiltratorFilter.empty()) ic->m_infiltratorFilter.parseString(src.infiltratorFilter.c_str());
			if (src.hasInfiltrateBlocked) ic->m_infiltrateBlocked = SageBinaryBinder::msToFramesDuration(src.infiltrateBlockedMs);
			if (!src.infiltrateFX.empty() && TheSageFXListStore) ic->m_infiltrateFX = TheSageFXListStore->findFXList(src.infiltrateFX.c_str());
			if (src.hasInfiltrateEva)
			{
				ic->m_evaInfiltrating = src.evaInfiltrating.c_str();
				ic->m_evaInfiltrated = src.evaInfiltrated.c_str();
			}
			if (!src.infiltrateStatus.empty()) assignAsciiVec(src.infiltrateStatus, ic->m_infiltrateStatus);
			ic->m_leaves = src.infiltrateObject.c_str();
			ic->m_deathVoice = src.infiltrateDeathVoice.c_str();
			if (!src.infiltrations.empty())
			{
				const auto &infSpec = src.infiltrations.back();
				const int effIdx = indexInList(infSpec.effect.c_str(), kInfiltrateEffectNames);
				if (effIdx >= 0)
					ic->m_effect = effIdx;
				if (infSpec.hasDuration)
				{
					const Int ms = infSpec.durationMs;
					ic->m_duration = ms > 0 ? (UnsignedInt)ceilf(ms * LOGICFRAMES_PER_SECOND / 1000.0f) : 0u;
					ic->m_forever = ms < 0 ? TRUE : FALSE;
				}
				if (infSpec.hasUnitDuration)
				{
					const Int ms = infSpec.unitDurationMs;
					ic->m_unitDuration = ms > 0 ? (UnsignedInt)ceilf(ms * LOGICFRAMES_PER_SECOND / 1000.0f) : 0u;
				}
				if (infSpec.hasAmount)
					ic->m_amount = SageBinaryBinder::iniQuantizeNum(infSpec.amount);
				if (!infSpec.unitsFilter.empty())
					ic->m_units.parseString(infSpec.unitsFilter.c_str());
				if (!infSpec.structuresFilter.empty())
					ic->m_structures.parseString(infSpec.structuresFilter.c_str());
			}
			return;
		}
		if (src.subKind == Sage::BinaryContainFamilySpec::CNT_RA3_SLAUGHTER)
		{
			RA3SlaughterHordeContainModuleData *sc = static_cast<RA3SlaughterHordeContainModuleData *>(md);
			if (!src.ra3SlaughterFilter.empty()) sc->m_slaughterFilter.parseString(src.ra3SlaughterFilter.c_str());
			if (src.hasRA3CashBackPercent) sc->m_cashBackPercent = SageBinaryBinder::iniQuantizeNum(src.ra3CashBackPercent);
			if (!src.ra3SlaughterFX.empty() && TheSageFXListStore) sc->m_slaughterFX = TheSageFXListStore->findFXList(src.ra3SlaughterFX.c_str());
			return;
		}
		return;
	}

	OpenContainModuleData *oc = static_cast<OpenContainModuleData *>(md);
	if (src.hasContainMax)
		oc->m_containMax = src.containMax;
	if (!src.enterSound.empty())
		bindAudioEventFromName(src.enterSound, oc->m_enterSound);
	if (!src.exitSound.empty())
		bindAudioEventFromName(src.exitSound, oc->m_exitSound);
	if (src.hasDamagePercentToUnits)
		oc->m_damagePercentageToUnits = SageBinaryBinder::iniQuantizeNum(src.damagePercentToUnitsPct) / 100.0f;
	if (src.hasBurnedDeathToUnits)
		oc->m_isBurnedDeathToUnits = src.burnedDeathToUnits ? TRUE : FALSE;
	if (src.hasAllowInsideKindOf)
		bindBitFlagsTokens(src.allowInsideKindOf, oc->m_allowInsideKindOf);
	if (src.hasForbidInsideKindOf)
		bindBitFlagsTokens(src.forbidInsideKindOf, oc->m_forbidInsideKindOf);
	if (src.hasPassengersAllowedToFire)
		oc->m_passengersAllowedToFire = src.passengersAllowedToFire ? TRUE : FALSE;
	if (src.hasPassengersInTurret)
		oc->m_passengersInTurret = src.passengersInTurret ? TRUE : FALSE;
	if (src.hasNumberOfExitPaths)
		oc->m_numberOfExitPaths = src.numberOfExitPaths;
	if (src.hasDoorOpenTime)
		oc->m_doorOpenTime = SageBinaryBinder::msToFramesDuration(src.doorOpenTimeMs);
	if (src.hasWeaponBonusPassed)
		oc->m_weaponBonusPassedToPassengers = src.weaponBonusPassedToPassengers ? TRUE : FALSE;
	if (src.hasAllowAlliesInside)
		oc->m_allowAlliesInside = src.allowAlliesInside ? TRUE : FALSE;
	if (src.hasAllowEnemiesInside)
		oc->m_allowEnemiesInside = src.allowEnemiesInside ? TRUE : FALSE;
	if (src.hasAllowNeutralInside)
		oc->m_allowNeutralInside = src.allowNeutralInside ? TRUE : FALSE;
	if (src.hasAllowOwnPlayerInside)
		oc->m_allowOwnPlayerInside = src.allowOwnPlayerInside ? TRUE : FALSE;
	if (!src.passengerFilter.empty())
		oc->m_passengerFilter.parseString(src.passengerFilter.c_str());
	if (!src.firePointBone.empty())
		oc->m_firePointBone = src.firePointBone.c_str();
	for (const auto &puSpec : src.passengerUpgrades)
	{
		OpenContainModuleData::PassengerUpgrade pu;
		pu.upgrade = puSpec.first.c_str();
		if (!puSpec.second.empty())
			pu.filter.parseString(puSpec.second.c_str());
		oc->m_passengerUpgrades.push_back(std::move(pu));
	}
	if (src.hasDieMux)
		bindZHDieMuxData(src.dieMux, oc->m_dieMuxData);

	switch (src.subKind)
	{
	case Sage::BinaryContainFamilySpec::CNT_TRANSPORT:
	{
		TransportContainModuleData *tc = static_cast<TransportContainModuleData *>(md);
		if (src.hasSlots) tc->m_slotCapacity = src.slots;
		if (src.hasScatterNearbyOnExit) tc->m_scatterNearbyOnExit = src.scatterNearbyOnExit ? TRUE : FALSE;
		if (src.hasOrientLikeContainerOnExit) tc->m_orientLikeContainerOnExit = src.orientLikeContainerOnExit ? TRUE : FALSE;
		if (src.hasKeepContainerVelocityOnExit) tc->m_keepContainerVelocityOnExit = src.keepContainerVelocityOnExit ? TRUE : FALSE;
		if (src.hasGoAggressiveOnExit) tc->m_goAggressiveOnExit = src.goAggressiveOnExit ? TRUE : FALSE;
		if (src.hasResetMoodCheckTimeOnExit) tc->m_resetMoodCheckTimeOnExit = src.resetMoodCheckTimeOnExit ? TRUE : FALSE;
		if (src.hasDestroyRidersNotFree) tc->m_destroyRidersWhoAreNotFreeToExit = src.destroyRidersNotFree ? TRUE : FALSE;
		if (!src.exitBone.empty()) tc->m_exitBone = src.exitBone.c_str();
		if (src.hasExitPitchRate) tc->m_exitPitchRate = SageBinaryBinder::degPerSecToRadPerFrame(src.exitPitchRateDegPerSec);
		if (!src.initialPayloadName.empty())
		{
			tc->m_initialPayload.name.set(src.initialPayloadName.c_str());
			tc->m_initialPayload.count = src.initialPayloadCount;
		}
		if (src.hasHealthRegen) tc->m_healthRegen = SageBinaryBinder::iniQuantizeNum(src.healthRegenPctPerSec);
		if (src.hasExitDelay) tc->m_exitDelay = SageBinaryBinder::msToFramesDuration(src.exitDelayMs);
		if (src.hasArmedRidersUpgrade) tc->m_armedRidersUpgradeWeaponSet = src.armedRidersUpgradeWeaponSet ? TRUE : FALSE;
		if (src.hasDelayExitInAir) tc->m_isDelayExitInAir = src.delayExitInAir ? TRUE : FALSE;
		break;
	}
	case Sage::BinaryContainFamilySpec::CNT_GARRISON:
	{
		GarrisonContainModuleData *gc = static_cast<GarrisonContainModuleData *>(md);
		if (src.hasMobileGarrison) gc->m_mobileGarrison = src.mobileGarrison ? TRUE : FALSE;
		if (src.hasHealObjects) gc->m_doIHealObjects = src.healObjects ? TRUE : FALSE;
		if (src.hasTimeForFullHeal) gc->m_framesForFullHeal = ConvertDurationFromMsecsToFrames(SageBinaryBinder::iniQuantizeNum(src.timeForFullHealMs));
		if (!src.initialRosterName.empty())
		{
			gc->m_initialRoster.templateName.set(src.initialRosterName.c_str());
			gc->m_initialRoster.count = src.initialRosterCount;
		}
		if (src.hasImmuneToClearBuilding) gc->m_immuneToClearBuildingAttacks = src.immuneToClearBuilding ? TRUE : FALSE;
		if (src.hasIsEnclosingContainer) gc->m_isEnclosingContainer = src.isEnclosingContainer ? TRUE : FALSE;
		if (src.hasPassengersHoldFire) gc->m_passengersHoldFire = src.passengersHoldFire ? TRUE : FALSE;
		break;
	}
	default:
		break;
	}
}

void bindSlowDeathAndStructData(const Sage::BinarySlowDeathAndStructSpec &src, const std::string &className, ModuleData *md)
{
	switch (src.subKind)
	{
	case Sage::BinarySlowDeathAndStructSpec::SDS_SLOW_DEATH:
	{
		static const char *const kPhaseNames[] = { "INITIAL", "MIDPOINT", "FINAL", nullptr };
		if (className == "RA3SlowDeathBehavior" || className == "RA3ShipSlowDeathBehavior" ||
		    className == "RA3HelicopterSlowDeathBehavior" || className == "CC3HelicopterSlowDeathBehavior")
		{
			RA3SlowDeathBehaviorModuleData *sd = static_cast<RA3SlowDeathBehaviorModuleData *>(md);
			if (src.hasSinkRate) sd->m_sinkRate = SageBinaryBinder::velocityToPerFrame(src.sinkRateUnitsPerSec);
			if (src.hasProbabilityModifier) sd->m_probabilityModifier = src.probabilityModifier;
			if (src.hasModifierBonusPerOverkill) sd->m_modifierBonusPerOverkillPercent = SageBinaryBinder::iniQuantizeNum(src.modifierBonusPerOverkillPct) / 100.0f;
			if (src.hasSinkDelay) sd->m_sinkDelay = SageBinaryBinder::msToFramesDuration(src.sinkDelayMs);
			if (src.hasSinkDelayVariance) sd->m_sinkDelayVariance = SageBinaryBinder::msToFramesDuration(src.sinkDelayVarianceMs);
			if (src.hasDestructionDelay) sd->m_destructionDelay = SageBinaryBinder::msToFramesDuration(src.destructionDelayMs);
			if (src.hasDestructionDelayVariance) sd->m_destructionDelayVariance = SageBinaryBinder::msToFramesDuration(src.destructionDelayVarianceMs);
			if (src.hasDestructionAltitude) sd->m_destructionAltitude = SageBinaryBinder::iniQuantizeNum(src.destructionAltitude);
			for (const auto &pe : src.fxPhases)
			{
				const int ph = indexInList(pe.phase.c_str(), kPhaseNames);
				if (ph >= 0 && ph < SD_PHASE_COUNT)
				{
					for (const std::string &nm : pe.names)
					{
						const SageFXList *fxl = TheSageFXListStore ? TheSageFXListStore->findFXList(nm.c_str()) : nullptr;
						sd->m_fx[ph].push_back(fxl);
						if (fxl)
							sd->m_maskOfLoadedEffects |= RA3SlowDeathBehaviorModuleData::HAS_FX;
					}
				}
			}
			for (const auto &pe : src.oclPhases)
			{
				const int ph = indexInList(pe.phase.c_str(), kPhaseNames);
				if (ph >= 0 && ph < SD_PHASE_COUNT)
				{
					for (const std::string &nm : pe.names)
					{
						const RA3ObjectCreationList *ocl = TheRA3ObjectCreationListStore ? TheRA3ObjectCreationListStore->findObjectCreationList(nm.c_str()) : nullptr;
						sd->m_ocls[ph].push_back(ocl);
						if (ocl)
							sd->m_maskOfLoadedEffects |= RA3SlowDeathBehaviorModuleData::HAS_OCL;
					}
				}
			}
			for (const auto &pe : src.weaponPhases)
			{
				const int ph = indexInList(pe.phase.c_str(), kPhaseNames);
				if (ph >= 0 && ph < SD_PHASE_COUNT)
				{
					for (const std::string &nm : pe.names)
					{
						const WeaponTemplate *wt = TheWeaponStore ? TheWeaponStore->findWeaponTemplate(AsciiString(nm.c_str())) : nullptr;
						sd->m_weapons[ph].push_back(wt);
						if (wt)
							sd->m_maskOfLoadedEffects |= RA3SlowDeathBehaviorModuleData::HAS_WEAPON;
					}
				}
			}
			for (const auto &pe : src.ra3SoundPhases)
			{
				const int ph = indexInList(pe.phase.c_str(), kPhaseNames);
				if (ph >= 0 && ph < SD_PHASE_COUNT)
				{
					for (const std::string &nm : pe.names)
						sd->m_sounds[ph].push_back(AsciiString(nm.c_str()));
				}
			}
			if (src.hasFlingForce) sd->m_flingForce = SageBinaryBinder::iniQuantizeNum(src.flingForce);
			if (src.hasFlingForceVariance) sd->m_flingForceVariance = SageBinaryBinder::iniQuantizeNum(src.flingForceVariance);
			if (src.hasFlingPitch) sd->m_flingPitch = SageBinaryBinder::degToRad(src.flingPitchDeg);
			if (src.hasFlingPitchVariance) sd->m_flingPitchVariance = SageBinaryBinder::degToRad(src.flingPitchVarianceDeg);
			if (!src.ra3DeathFlags.empty()) bindBitFlagsTokens(src.ra3DeathFlags, sd->m_deathFlags);
			sd->m_fade = src.ra3Fade ? TRUE : FALSE;
			if (src.hasRA3FadeTime) sd->m_fadeTime = SageBinaryBinder::msToFramesDuration(src.ra3FadeTimeMs);
			if (src.hasRA3FadeDelay) sd->m_fadeDelay = SageBinaryBinder::msToFramesDuration(src.ra3FadeDelayMs);
			if (src.hasRA3SinkDelayR4) sd->m_sinkDelayR4 = SageBinaryBinder::msToFramesDuration(src.ra3SinkDelayR4Ms);
			if (src.hasRA3DestructionDelayR4) sd->m_destructionDelayR4 = SageBinaryBinder::msToFramesDuration(src.ra3DestructionDelayR4Ms);
			if (src.hasRA3FadeDelayR4) sd->m_fadeDelayR4 = SageBinaryBinder::msToFramesDuration(src.ra3FadeDelayR4Ms);
			if (src.hasRA3SinkRatePerFrame) sd->m_sinkRatePerFrame = SageBinaryBinder::iniQuantizeNum(src.ra3SinkRatePerFrame);
			if (src.hasDieMux) bindRA3DieMuxData(src.dieMux, sd->m_dieMuxData);
			if (className == "RA3ShipSlowDeathBehavior")
			{
				RA3ShipSlowDeathBehaviorModuleData *ssd = static_cast<RA3ShipSlowDeathBehaviorModuleData *>(md);
				if (src.hasRA3ShipSlowDeath) ssd->m_shipSeconds = SageBinaryBinder::iniQuantizeNum(src.ra3ShipSeconds);
				if (src.hasRA3WreckDetonate) ssd->m_wreckDetonate = SageBinaryBinder::iniQuantizeNum(src.ra3WreckDetonate);
				if (src.hasRA3WreckFallAccel) ssd->m_wreckFallAccel = SageBinaryBinder::iniQuantizeNum(src.ra3WreckFallAccel);
				if (src.hasRA3WreckFallTerminal) ssd->m_wreckFallTerminal = SageBinaryBinder::iniQuantizeNum(src.ra3WreckFallTerminal);
				if (src.hasRA3WreckFallDamping) ssd->m_wreckFallDamping = SageBinaryBinder::iniQuantizeNum(src.ra3WreckFallDamping);
			}
			else if (className == "RA3HelicopterSlowDeathBehavior" || className == "CC3HelicopterSlowDeathBehavior")
			{
				RA3HelicopterSlowDeathBehaviorModuleData *hsd = static_cast<RA3HelicopterSlowDeathBehaviorModuleData *>(md);
				if (src.hasHeliOrbitTurnRate) hsd->m_spiralOrbitTurnRate = SageBinaryBinder::degPerSecToRadPerFrame(src.heliOrbitTurnRateDegPerSec);
				if (src.hasHeliOrbitFwdSpeed) hsd->m_spiralOrbitForwardSpeed = SageBinaryBinder::velocityToPerFrame(src.heliOrbitFwdSpeed);
				if (src.hasHeliOrbitFwdDamping) hsd->m_spiralOrbitForwardSpeedDamping = SageBinaryBinder::iniQuantizeNum(src.heliOrbitFwdDamping);
				if (src.hasHeliMinSelfSpin) hsd->m_minSelfSpin = SageBinaryBinder::degPerSecToRadPerFrame(src.heliMinSelfSpinDegPerSec);
				if (src.hasHeliMaxSelfSpin) hsd->m_maxSelfSpin = SageBinaryBinder::degPerSecToRadPerFrame(src.heliMaxSelfSpinDegPerSec);
				if (src.hasHeliSelfSpinUpdateDelay) hsd->m_selfSpinUpdateDelay = (Real)SageBinaryBinder::msToFramesDuration(src.heliSelfSpinUpdateDelayMs);
				if (src.hasHeliSelfSpinUpdateAmount) hsd->m_selfSpinUpdateAmount = SageBinaryBinder::degPerSecToRadPerFrame(src.heliSelfSpinUpdateAmountDegPerSec);
				if (src.hasHeliFallHowFast) hsd->m_fallHowFast = SageBinaryBinder::iniQuantizeNum(src.heliFallHowFastPct) / 100.0f;
				if (src.hasHeliMaxBraking) hsd->m_maxBraking = SageBinaryBinder::accelToPerFrameSq(src.heliMaxBraking);
				if (!src.heliSoundDeathLoop.empty()) hsd->m_soundDeathLoop = src.heliSoundDeathLoop.c_str();
				if (src.hasHeliMinBladeFlyOffDelay) hsd->m_minBladeFlyOffDelay = (Real)SageBinaryBinder::msToFramesDuration(src.heliMinBladeFlyOffDelayMs);
				if (src.hasHeliMaxBladeFlyOffDelay) hsd->m_maxBladeFlyOffDelay = (Real)SageBinaryBinder::msToFramesDuration(src.heliMaxBladeFlyOffDelayMs);
				if (!src.heliBladeObjectName.empty()) hsd->m_bladeObjectName = src.heliBladeObjectName.c_str();
				if (!src.heliBladeBoneName.empty()) hsd->m_bladeBoneName = src.heliBladeBoneName.c_str();
				if (!src.heliFXBlade.empty() && TheSageFXListStore) hsd->m_fxBlade = TheSageFXListStore->findFXList(src.heliFXBlade.c_str());
				if (!src.heliOCLBlade.empty() && TheRA3ObjectCreationListStore) hsd->m_oclBlade = TheRA3ObjectCreationListStore->findObjectCreationList(src.heliOCLBlade.c_str());
				if (!src.heliFXHitGround.empty() && TheSageFXListStore) hsd->m_fxHitGround = TheSageFXListStore->findFXList(src.heliFXHitGround.c_str());
				if (!src.heliOCLHitGround.empty() && TheRA3ObjectCreationListStore) hsd->m_oclHitGround = TheRA3ObjectCreationListStore->findObjectCreationList(src.heliOCLHitGround.c_str());
				if (!src.heliFXFinalBlowUp.empty() && TheSageFXListStore) hsd->m_fxFinalBlowUp = TheSageFXListStore->findFXList(src.heliFXFinalBlowUp.c_str());
				if (!src.heliOCLFinalBlowUp.empty() && TheRA3ObjectCreationListStore) hsd->m_oclFinalBlowUp = TheRA3ObjectCreationListStore->findObjectCreationList(src.heliOCLFinalBlowUp.c_str());
				if (src.hasHeliDelayFromGround) hsd->m_delayFromGroundToFinalDeath = (Real)SageBinaryBinder::msToFramesDuration(src.heliDelayFromGroundMs);
				if (!src.heliFinalRubbleObject.empty()) hsd->m_finalRubbleObject = src.heliFinalRubbleObject.c_str();
				if (!src.heliOCLEjectPilot.empty() && TheRA3ObjectCreationListStore) hsd->m_oclEjectPilot = TheRA3ObjectCreationListStore->findObjectCreationList(src.heliOCLEjectPilot.c_str());
				if (!src.heliAttachParticle.empty()) hsd->m_attachParticleName = src.heliAttachParticle.c_str();
				if (!src.heliAttachParticleBone.empty())
				{
					hsd->m_attachParticleBone = src.heliAttachParticleBone.c_str();
					hsd->m_hasAttachParticleBone = TRUE;
				}
				if (src.heliHasAttachParticleLoc)
				{
					hsd->m_attachParticleLoc.x = SageBinaryBinder::iniQuantizeNum(src.heliAttachLocX);
					hsd->m_attachParticleLoc.y = SageBinaryBinder::iniQuantizeNum(src.heliAttachLocY);
					hsd->m_attachParticleLoc.z = SageBinaryBinder::iniQuantizeNum(src.heliAttachLocZ);
				}
			}
		}
		else
		{
			SlowDeathBehaviorModuleData *sd = static_cast<SlowDeathBehaviorModuleData *>(md);
			if (src.hasSinkRate) sd->m_sinkRate = SageBinaryBinder::velocityToPerFrame(src.sinkRateUnitsPerSec);
			if (src.hasProbabilityModifier) sd->m_probabilityModifier = src.probabilityModifier;
			if (src.hasModifierBonusPerOverkill) sd->m_modifierBonusPerOverkillPercent = SageBinaryBinder::iniQuantizeNum(src.modifierBonusPerOverkillPct) / 100.0f;
			if (src.hasSinkDelay) sd->m_sinkDelay = SageBinaryBinder::msToFramesDuration(src.sinkDelayMs);
			if (src.hasSinkDelayVariance) sd->m_sinkDelayVariance = SageBinaryBinder::msToFramesDuration(src.sinkDelayVarianceMs);
			if (src.hasDestructionDelay) sd->m_destructionDelay = SageBinaryBinder::msToFramesDuration(src.destructionDelayMs);
			if (src.hasDestructionDelayVariance) sd->m_destructionDelayVariance = SageBinaryBinder::msToFramesDuration(src.destructionDelayVarianceMs);
			if (src.hasDestructionAltitude) sd->m_destructionAltitude = SageBinaryBinder::iniQuantizeNum(src.destructionAltitude);
			for (const auto &pe : src.fxPhases)
			{
				const int ph = indexInList(pe.phase.c_str(), kPhaseNames);
				if (ph >= 0 && ph < SD_PHASE_COUNT)
				{
					for (const std::string &nm : pe.names)
					{
						const FXList *fxl = TheFXListStore ? TheFXListStore->findFXList(nm.c_str()) : nullptr;
						sd->m_fx[ph].push_back(fxl);
						if (fxl)
							sd->m_maskOfLoadedEffects |= SlowDeathBehaviorModuleData::HAS_FX;
					}
				}
			}
			for (const auto &pe : src.oclPhases)
			{
				const int ph = indexInList(pe.phase.c_str(), kPhaseNames);
				if (ph >= 0 && ph < SD_PHASE_COUNT)
				{
					for (const std::string &nm : pe.names)
					{
						const ObjectCreationList *ocl = TheObjectCreationListStore ? TheObjectCreationListStore->findObjectCreationList(nm.c_str()) : nullptr;
						sd->m_ocls[ph].push_back(ocl);
						if (ocl)
							sd->m_maskOfLoadedEffects |= SlowDeathBehaviorModuleData::HAS_OCL;
					}
				}
			}
			for (const auto &pe : src.weaponPhases)
			{
				const int ph = indexInList(pe.phase.c_str(), kPhaseNames);
				if (ph >= 0 && ph < SD_PHASE_COUNT)
				{
					for (const std::string &nm : pe.names)
					{
						const WeaponTemplate *wt = TheWeaponStore ? TheWeaponStore->findWeaponTemplate(AsciiString(nm.c_str())) : nullptr;
						sd->m_weapons[ph].push_back(wt);
						if (wt)
							sd->m_maskOfLoadedEffects |= SlowDeathBehaviorModuleData::HAS_WEAPON;
					}
				}
			}
			if (src.hasFlingForce) sd->m_flingForce = SageBinaryBinder::iniQuantizeNum(src.flingForce);
			if (src.hasFlingForceVariance) sd->m_flingForceVariance = SageBinaryBinder::iniQuantizeNum(src.flingForceVariance);
			if (src.hasFlingPitch) sd->m_flingPitch = SageBinaryBinder::degToRad(src.flingPitchDeg);
			if (src.hasFlingPitchVariance) sd->m_flingPitchVariance = SageBinaryBinder::degToRad(src.flingPitchVarianceDeg);
			if (src.hasDieMux) bindZHDieMuxData(src.dieMux, sd->m_dieMuxData);
		}
		break;
	}
	case Sage::BinarySlowDeathAndStructSpec::SDS_BUILDING_DESTRUCTION:
	{
		RA3BuildingDestructionModuleData *bd = static_cast<RA3BuildingDestructionModuleData *>(md);
		if (src.hasDieMux) bindRA3DieMuxData(src.dieMux, bd->m_dieMuxData);
		for (const auto &it : src.destructionItems)
		{
			RA3BuildingDestructionModuleData::Item item;
			item.bonePrefix = it.bonePrefix.c_str();
			if (!it.fx.empty() && TheSageFXListStore)
				item.fx = TheSageFXListStore->findFXList(it.fx.c_str());
			bd->m_items.push_back(std::move(item));
		}
		for (const auto &db : src.debrisItems)
		{
			RA3BuildingDestructionModuleData::Debris d;
			d.bonePrefix = db.bonePrefix.c_str();
			if (!db.object.empty())
				d.object = db.object.c_str();
			if (db.hasFling)
				d.fling = db.fling;
			bd->m_debris.push_back(std::move(d));
		}
		if (src.hasRA3DebrisPerSecond) bd->m_debrisPerSecond = SageBinaryBinder::iniQuantizeNum(src.ra3DebrisPerSecond);
		if (src.hasRA3DebrisDraw) bd->m_debrisDraw = src.ra3DebrisDraw;
		if (!src.ra3FillerMesh.empty()) bd->m_fillerMesh = src.ra3FillerMesh.c_str();
		break;
	}
	case Sage::BinarySlowDeathAndStructSpec::SDS_REPAIR:
	{
		RA3RepairUpdateModuleData *rp = static_cast<RA3RepairUpdateModuleData *>(md);
		if (src.hasHealPerSecond) rp->m_healPerSecond = SageBinaryBinder::iniQuantizeNum(src.healPerSecond);
		if (src.hasCostPercent)
		{
			for (int i = 0; i < 4; ++i)
				rp->m_costPercent[i] = SageBinaryBinder::iniQuantizeNum(src.costPercent[i]);
		}
		rp->m_toggleable = src.toggleable ? TRUE : FALSE;
		rp->m_repairableWhenDead = src.repairableWhenDead ? TRUE : FALSE;
		break;
	}
	case Sage::BinarySlowDeathAndStructSpec::SDS_WALL_PIECE:
	{
		RA3WallPieceModuleData *wp = static_cast<RA3WallPieceModuleData *>(md);
		if (!src.wallConnects.empty()) assignAsciiVec(src.wallConnects, wp->m_connects);
		if (src.hasMaxSegments) wp->m_maxSegments = src.maxSegments;
		if (!src.segmentCondition.empty()) wp->m_segmentCondition = src.segmentCondition.c_str();
		if (!src.segmentStatus.empty()) wp->m_segmentStatus = src.segmentStatus.c_str();
		wp->m_startAsSegment = src.startAsSegment ? TRUE : FALSE;
		break;
	}
	case Sage::BinarySlowDeathAndStructSpec::SDS_TOPPLE:
	{
		if (className == "RA3ToppleUpdate" || className == "CC3ToppleUpdate")
		{
			RA3ToppleUpdateModuleData *tp = static_cast<RA3ToppleUpdateModuleData *>(md);
			if (!src.toppleFX.empty() && TheSageFXListStore) tp->m_toppleFX = TheSageFXListStore->findFXList(src.toppleFX.c_str());
			if (!src.bounceFX.empty() && TheSageFXListStore) tp->m_bounceFX = TheSageFXListStore->findFXList(src.bounceFX.c_str());
			if (!src.stumpName.empty()) tp->m_stumpName = src.stumpName.c_str();
			if (src.hasKillWhenStartToppling) tp->m_killWhenStartToppled = src.killWhenStartToppling ? TRUE : FALSE;
			if (src.hasKillWhenFinishedToppling) tp->m_killWhenToppled = src.killWhenFinishedToppling ? TRUE : FALSE;
			if (src.hasKillStumpWhenToppled) tp->m_killStumpWhenToppled = src.killStumpWhenToppled ? TRUE : FALSE;
			if (src.hasToppleLeftOrRightOnly) tp->m_toppleLeftOrRightOnly = src.toppleLeftOrRightOnly ? TRUE : FALSE;
			if (src.hasReorientToppledRubble) tp->m_reorientToppledRubble = src.reorientToppledRubble ? TRUE : FALSE;
			if (src.hasInitialVelocityPercent) tp->m_initialVelocityPercent = SageBinaryBinder::iniQuantizeNum(src.initialVelocityPct) / 100.0f;
			if (src.hasInitialAccelPercent) tp->m_initialAccelPercent = SageBinaryBinder::iniQuantizeNum(src.initialAccelPct) / 100.0f;
			if (src.hasBounceVelocityPercent) tp->m_bounceVelocityPercent = SageBinaryBinder::iniQuantizeNum(src.bounceVelocityPct) / 100.0f;
			if (src.hasRA3MinimumToppleSpeed) tp->m_minimumToppleSpeed = SageBinaryBinder::iniQuantizeNum(src.ra3MinimumToppleSpeed);
			if (src.hasRA3CrushEqualLevelProps) tp->m_crushEqualLevelProps = src.ra3CrushEqualLevelProps ? TRUE : FALSE;
		}
		else
		{
			ToppleUpdateModuleData *tp = static_cast<ToppleUpdateModuleData *>(md);
			if (!src.toppleFX.empty() && TheFXListStore) tp->m_toppleFX = TheFXListStore->findFXList(src.toppleFX.c_str());
			if (!src.bounceFX.empty() && TheFXListStore) tp->m_bounceFX = TheFXListStore->findFXList(src.bounceFX.c_str());
			if (!src.stumpName.empty()) tp->m_stumpName = src.stumpName.c_str();
			if (src.hasKillWhenStartToppling) tp->m_killWhenStartToppled = src.killWhenStartToppling ? TRUE : FALSE;
			if (src.hasKillWhenFinishedToppling) tp->m_killWhenToppled = src.killWhenFinishedToppling ? TRUE : FALSE;
			if (src.hasKillStumpWhenToppled) tp->m_killStumpWhenToppled = src.killStumpWhenToppled ? TRUE : FALSE;
			if (src.hasToppleLeftOrRightOnly) tp->m_toppleLeftOrRightOnly = src.toppleLeftOrRightOnly ? TRUE : FALSE;
			if (src.hasReorientToppledRubble) tp->m_reorientToppledRubble = src.reorientToppledRubble ? TRUE : FALSE;
			if (src.hasInitialVelocityPercent) tp->m_initialVelocityPercent = SageBinaryBinder::iniQuantizeNum(src.initialVelocityPct) / 100.0f;
			if (src.hasInitialAccelPercent) tp->m_initialAccelPercent = SageBinaryBinder::iniQuantizeNum(src.initialAccelPct) / 100.0f;
			if (src.hasBounceVelocityPercent) tp->m_bounceVelocityPercent = SageBinaryBinder::iniQuantizeNum(src.bounceVelocityPct) / 100.0f;
		}
		break;
	}
	case Sage::BinarySlowDeathAndStructSpec::SDS_MINEFIELD:
	{
		static const char *const kRelNames[] = { "ENEMIES", "NEUTRAL", "ALLIES", nullptr };
		MinefieldBehaviorModuleData *mf = static_cast<MinefieldBehaviorModuleData *>(md);
		if (!src.detonationWeapon.empty() && TheWeaponStore) mf->m_detonationWeapon = TheWeaponStore->findWeaponTemplate(AsciiString(src.detonationWeapon.c_str()));
		if (!src.detonatedBy.empty())
		{
			Int bits = 0;
			for (const std::string &rn : src.detonatedBy)
			{
				if (_stricmp(rn.c_str(), "NONE") == 0) { bits = 0; break; }
				const int idx = indexInList(rn.c_str(), kRelNames);
				if (idx >= 0) bits |= (1 << idx);
			}
			mf->m_detonatedBy = bits;
		}
		if (src.hasStopsRegen) mf->m_stopsRegenAfterCreatorDies = src.stopsRegenAfterCreatorDies ? TRUE : FALSE;
		if (src.hasRegenerates) mf->m_regenerates = src.regenerates ? TRUE : FALSE;
		if (src.hasWorkersDetonate) mf->m_workersDetonate = src.workersDetonate ? TRUE : FALSE;
		if (src.hasCreatorDeathCheckRate) mf->m_creatorDeathCheckRate = SageBinaryBinder::msToFramesDuration(src.creatorDeathCheckRateMs);
		if (src.hasScootTime) mf->m_scootFromStartingPointTime = SageBinaryBinder::msToFramesDuration(src.scootTimeMs);
		if (src.hasNumVirtualMines) mf->m_numVirtualMines = src.numVirtualMines;
		if (src.hasRepeatDetonateThresh) mf->m_repeatDetonateMoveThresh = SageBinaryBinder::iniQuantizeNum(src.repeatDetonateMoveThresh);
		if (src.hasDegenPercent) mf->m_healthPercentToDrainPerSecond = SageBinaryBinder::iniQuantizeNum(src.degenPctPerSec) / 100.0f;
		if (!src.creationList.empty() && TheObjectCreationListStore) mf->m_ocl = TheObjectCreationListStore->findObjectCreationList(src.creationList.c_str());
		break;
	}
	case Sage::BinarySlowDeathAndStructSpec::SDS_STEALTH:
	{
		static const char *const kStealthLevelNames[] = {
			"ATTACKING", "MOVING", "USING_ABILITY", "FIRING_PRIMARY", "FIRING_SECONDARY",
			"FIRING_TERTIARY", "NO_BLACK_MARKET", "TAKING_DAMAGE", "RIDERS_ATTACKING", "REALLY_DAMAGED", nullptr
		};
		StealthUpdateModuleData *su = static_cast<StealthUpdateModuleData *>(md);
		if (src.hasStealthDelay) su->m_stealthDelay = SageBinaryBinder::msToFramesDuration(src.stealthDelayMs);
		if (src.hasMoveThresholdSpeed) su->m_stealthSpeed = SageBinaryBinder::velocityToPerFrame(src.moveThresholdSpeed);
		if (!src.stealthForbiddenConditions.empty())
		{
			UnsignedInt lvl = 0;
			for (const std::string &cn : src.stealthForbiddenConditions)
			{
				if (_stricmp(cn.c_str(), "NONE") == 0) { lvl = 0; break; }
				const int idx = indexInList(cn.c_str(), kStealthLevelNames);
				if (idx >= 0) lvl |= (1u << idx);
			}
			su->m_stealthLevel = lvl;
		}
		if (!src.hintDetectableConditions.empty()) bindBitFlagsTokens(src.hintDetectableConditions, su->m_hintDetectableStates);
		if (!src.stealthRequiredStatus.empty()) bindBitFlagsTokens(src.stealthRequiredStatus, su->m_requiredStatus);
		if (!src.stealthForbiddenStatus.empty()) bindBitFlagsTokens(src.stealthForbiddenStatus, su->m_forbiddenStatus);
		if (src.hasFriendlyOpacityMin) su->m_friendlyOpacityMin = SageBinaryBinder::iniQuantizeNum(src.friendlyOpacityMinPct) / 100.0f;
		if (src.hasFriendlyOpacityMax) su->m_friendlyOpacityMax = SageBinaryBinder::iniQuantizeNum(src.friendlyOpacityMaxPct) / 100.0f;
		if (src.hasPulseFrequency) su->m_pulseFrames = SageBinaryBinder::msToFramesDuration(src.pulseFrequencyMs);
		if (src.hasDisguisesAsTeam) su->m_teamDisguised = src.disguisesAsTeam ? TRUE : FALSE;
		if (src.hasRevealDistance) su->m_revealDistanceFromTarget = SageBinaryBinder::iniQuantizeNum(src.revealDistanceFromTarget);
		if (src.hasOrderIdleEnemies) su->m_orderIdleEnemiesToAttackMeUponReveal = src.orderIdleEnemies ? TRUE : FALSE;
		if (!src.disguiseFX.empty() && TheFXListStore) su->m_disguiseFX = const_cast<FXList *>(TheFXListStore->findFXList(src.disguiseFX.c_str()));
		if (!src.disguiseRevealFX.empty() && TheFXListStore) su->m_disguiseRevealFX = const_cast<FXList *>(TheFXListStore->findFXList(src.disguiseRevealFX.c_str()));
		if (src.hasDisguiseTransitionTime) su->m_disguiseTransitionFrames = SageBinaryBinder::msToFramesDuration(src.disguiseTransitionMs);
		if (src.hasDisguiseRevealTransitionTime) su->m_disguiseRevealTransitionFrames = SageBinaryBinder::msToFramesDuration(src.disguiseRevealTransitionMs);
		if (src.hasInnateStealth) su->m_innateStealth = src.innateStealth ? TRUE : FALSE;
		if (src.hasUseRiderStealth) su->m_useRiderStealth = src.useRiderStealth ? TRUE : FALSE;
		if (!src.enemyDetectionEvaEvent.empty()) su->m_enemyDetectionEvaEvent = Eva::nameToMessage(AsciiString(src.enemyDetectionEvaEvent.c_str()));
		if (!src.ownDetectionEvaEvent.empty()) su->m_ownDetectionEvaEvent = Eva::nameToMessage(AsciiString(src.ownDetectionEvaEvent.c_str()));
		if (src.hasBlackMarketCheckDelay) su->m_blackMarketCheckFrames = SageBinaryBinder::msToFramesDuration(src.blackMarketCheckMs);
		if (src.hasGrantedBySpecialPower) su->m_grantedBySpecialPower = src.grantedBySpecialPower ? TRUE : FALSE;
		if (src.hasGrantKeptOnCommands) su->m_grantKeptOnCommands = src.grantKeptOnCommands ? TRUE : FALSE;
		su->m_cc3Camouflage = src.ra3Camouflage ? TRUE : FALSE;
		if (!src.kwRequiredUpgrades.empty())
			assignAsciiVec(src.kwRequiredUpgrades, su->m_kwRequiredUpgrades);
		break;
	}
	case Sage::BinarySlowDeathAndStructSpec::SDS_STEALTH_DETECTOR:
	{
		if (className == "RA3StealthDetectorUpdate" || className == "CC3StealthDetectorUpdate")
		{
			RA3StealthDetectorUpdateModuleData *sdu = static_cast<RA3StealthDetectorUpdateModuleData *>(md);
			bindRA3UpgradeMuxData(src.detectorMux, sdu->m_upgradeMuxData);
			if (!src.detectorRequiredUpgrade.empty()) sdu->m_requiredUpgrade = src.detectorRequiredUpgrade.c_str();
			if (src.hasDetectionRate) sdu->m_updateRate = SageBinaryBinder::msToFramesDuration(src.detectionRateMs);
			if (src.hasDetectionRange) sdu->m_detectionRange = SageBinaryBinder::iniQuantizeNum(src.detectionRange);
			sdu->m_initiallyDisabled = src.detectorInitiallyDisabled ? TRUE : FALSE;
			if (!src.pingSound.empty()) bindAudioEventFromName(src.pingSound, sdu->m_pingSound);
			if (!src.loudPingSound.empty()) bindAudioEventFromName(src.loudPingSound, sdu->m_loudPingSound);
			if (!src.irBeaconParticleSys.empty() && TheParticleSystemManager) sdu->m_IRBeaconParticleSysTmpl = TheParticleSystemManager->findTemplate(AsciiString(src.irBeaconParticleSys.c_str()));
			if (!src.irParticleSys.empty() && TheParticleSystemManager) sdu->m_IRParticleSysTmpl = TheParticleSystemManager->findTemplate(AsciiString(src.irParticleSys.c_str()));
			if (!src.irBrightParticleSys.empty() && TheParticleSystemManager) sdu->m_IRBrightParticleSysTmpl = TheParticleSystemManager->findTemplate(AsciiString(src.irBrightParticleSys.c_str()));
			if (!src.irGridParticleSys.empty() && TheParticleSystemManager) sdu->m_IRGridParticleSysTmpl = TheParticleSystemManager->findTemplate(AsciiString(src.irGridParticleSys.c_str()));
			if (!src.irParticleSysBone.empty()) sdu->m_IRParticleSysBone = src.irParticleSysBone.c_str();
			if (!src.extraRequiredKindOf.empty()) bindBitFlagsTokens(src.extraRequiredKindOf, sdu->m_extraDetectKindof);
			if (!src.extraForbiddenKindOf.empty()) bindBitFlagsTokens(src.extraForbiddenKindOf, sdu->m_extraDetectKindofNot);
			sdu->m_canDetectWhileGarrisoned = src.canDetectWhileGarrisoned ? TRUE : FALSE;
			sdu->m_canDetectWhileTransported = src.canDetectWhileContained ? TRUE : FALSE;
		}
		else
		{
			StealthDetectorUpdateModuleData *sdu = static_cast<StealthDetectorUpdateModuleData *>(md);
			if (src.hasDetectionRate) sdu->m_updateRate = SageBinaryBinder::msToFramesDuration(src.detectionRateMs);
			if (src.hasDetectionRange) sdu->m_detectionRange = SageBinaryBinder::iniQuantizeNum(src.detectionRange);
			sdu->m_initiallyDisabled = src.detectorInitiallyDisabled ? TRUE : FALSE;
			if (!src.pingSound.empty()) bindAudioEventFromName(src.pingSound, sdu->m_pingSound);
			if (!src.loudPingSound.empty()) bindAudioEventFromName(src.loudPingSound, sdu->m_loudPingSound);
			if (!src.irBeaconParticleSys.empty() && TheParticleSystemManager) sdu->m_IRBeaconParticleSysTmpl = TheParticleSystemManager->findTemplate(AsciiString(src.irBeaconParticleSys.c_str()));
			if (!src.irParticleSys.empty() && TheParticleSystemManager) sdu->m_IRParticleSysTmpl = TheParticleSystemManager->findTemplate(AsciiString(src.irParticleSys.c_str()));
			if (!src.irBrightParticleSys.empty() && TheParticleSystemManager) sdu->m_IRBrightParticleSysTmpl = TheParticleSystemManager->findTemplate(AsciiString(src.irBrightParticleSys.c_str()));
			if (!src.irGridParticleSys.empty() && TheParticleSystemManager) sdu->m_IRGridParticleSysTmpl = TheParticleSystemManager->findTemplate(AsciiString(src.irGridParticleSys.c_str()));
			if (!src.irParticleSysBone.empty()) sdu->m_IRParticleSysBone = src.irParticleSysBone.c_str();
			if (!src.extraRequiredKindOf.empty()) bindBitFlagsTokens(src.extraRequiredKindOf, sdu->m_extraDetectKindof);
			if (!src.extraForbiddenKindOf.empty()) bindBitFlagsTokens(src.extraForbiddenKindOf, sdu->m_extraDetectKindofNot);
			sdu->m_canDetectWhileGarrisoned = src.canDetectWhileGarrisoned ? TRUE : FALSE;
			sdu->m_canDetectWhileTransported = src.canDetectWhileContained ? TRUE : FALSE;
		}
		break;
	}
	case Sage::BinarySlowDeathAndStructSpec::SDS_BRIDGE_BUILDER:
	{
		RA3BridgeBuilderBehaviorModuleData *bb = static_cast<RA3BridgeBuilderBehaviorModuleData *>(md);
		if (!src.endCap.empty()) bb->m_endCap = src.endCap.c_str();
		if (!src.endCap2.empty()) bb->m_endCap2 = src.endCap2.c_str();
		bb->m_endCapLen = SageBinaryBinder::iniQuantizeNum(src.endCapLen);
		if (!src.centerPiece.empty()) bb->m_centerPiece = src.centerPiece.c_str();
		bb->m_centerPieceLen = SageBinaryBinder::iniQuantizeNum(src.centerPieceLen);
		if (!src.centerPieceB.empty()) bb->m_centerPieceB = src.centerPieceB.c_str();
		bb->m_centerPieceBLen = SageBinaryBinder::iniQuantizeNum(src.centerPieceBLen);
		bb->m_width = SageBinaryBinder::iniQuantizeNum(src.bridgeWidth);
		if (!src.gateHouse.empty()) bb->m_gateHouse = src.gateHouse.c_str();
		if (!src.gateHouse2.empty()) bb->m_gateHouse2 = src.gateHouse2.c_str();
		if (src.hasDamageNeighborsAt) bb->m_damageNeighborsAt = SageBinaryBinder::iniQuantizeNum(src.damageNeighborsAt);
		bb->m_partRangeMin = SageBinaryBinder::iniQuantizeNum(src.partRangeMin);
		bb->m_partRangeMax = SageBinaryBinder::iniQuantizeNum(src.partRangeMax);
		if (!src.partRangeModifier.empty()) bb->m_partRangeModifier = src.partRangeModifier.c_str();
		break;
	}
	default:
		break;
	}
}

void bindZHCrateBaseData(const Sage::BinaryPart5AndCrateSpec &src, CrateCollideModuleData *cc)
{
	if (!src.crateRequiredKindOf.empty()) bindBitFlagsTokens(src.crateRequiredKindOf, cc->m_kindof);
	if (!src.crateForbiddenKindOf.empty()) bindBitFlagsTokens(src.crateForbiddenKindOf, cc->m_kindofnot);
	cc->m_isForbidOwnerPlayer = src.forbidOwnerPlayer ? TRUE : FALSE;
	cc->m_isBuildingPickup = src.buildingPickup ? TRUE : FALSE;
	cc->m_isHumanOnlyPickup = src.humanOnly ? TRUE : FALSE;
	cc->m_allowMultiPickup = src.allowMultiPickup ? TRUE : FALSE;
	if (!src.pickupScience.empty())
		cc->m_pickupScience = INI::scanScience(src.pickupScience.c_str());
	if (!src.executeFX.empty() && TheFXListStore) cc->m_executeFX = const_cast<FXList *>(TheFXListStore->findFXList(src.executeFX.c_str()));
	if (!src.executeAnimation.empty()) cc->m_executionAnimationTemplate = src.executeAnimation.c_str();
	if (src.executeAnimationTime != 0.0f) cc->m_executeAnimationDisplayTimeInSeconds = SageBinaryBinder::iniQuantizeNum(src.executeAnimationTime);
	if (src.executeAnimationZRise != 0.0f) cc->m_executeAnimationZRisePerSecond = SageBinaryBinder::iniQuantizeNum(src.executeAnimationZRise);
	if (src.hasExecuteAnimationFades) cc->m_executeAnimationFades = src.executeAnimationFades ? TRUE : FALSE;
}

void bindRA3CrateBaseData(const Sage::BinaryPart5AndCrateSpec &src, RA3CrateCollideModuleData *cc)
{
	if (!src.crateRequiredKindOf.empty()) bindBitFlagsTokens(src.crateRequiredKindOf, cc->m_kindof);
	if (!src.crateForbiddenKindOf.empty()) bindBitFlagsTokens(src.crateForbiddenKindOf, cc->m_kindofnot);
	cc->m_isForbidOwnerPlayer = src.forbidOwnerPlayer ? TRUE : FALSE;
	cc->m_isBuildingPickup = src.buildingPickup ? TRUE : FALSE;
	cc->m_isHumanOnlyPickup = src.humanOnly ? TRUE : FALSE;
	cc->m_allowMultiPickup = src.allowMultiPickup ? TRUE : FALSE;
	if (!src.pickupScience.empty())
		cc->m_pickupScience = TheRA3PlayerTechStore ? TheRA3PlayerTechStore->findPlayerTech(AsciiString(src.pickupScience.c_str())) : nullptr;
	if (!src.executeFX.empty() && TheSageFXListStore) cc->m_executeFX = TheSageFXListStore->findFXList(src.executeFX.c_str());
	if (!src.executeAudioEvent.empty()) cc->m_executeAudioEvent = src.executeAudioEvent.c_str();
	if (src.hasKillOnPickup) cc->m_killOnPickup = src.killOnPickup ? TRUE : FALSE;
	if (!src.executeAnimation.empty()) cc->m_executionAnimationTemplate = src.executeAnimation.c_str();
	if (src.executeAnimationTime != 0.0f) cc->m_executeAnimationDisplayTimeInSeconds = SageBinaryBinder::iniQuantizeNum(src.executeAnimationTime);
	if (src.executeAnimationZRise != 0.0f) cc->m_executeAnimationZRisePerSecond = SageBinaryBinder::iniQuantizeNum(src.executeAnimationZRise);
	if (src.hasExecuteAnimationFades) cc->m_executeAnimationFades = src.executeAnimationFades ? TRUE : FALSE;
}

void bindPart5AndCrateData(const Sage::BinaryPart5AndCrateSpec &src, const std::string &className, ModuleData *md)
{
	switch (src.subKind)
	{
	case Sage::BinaryPart5AndCrateSpec::P5C_ADD_TO_LIFT:
	{
		RA3AddToLiftSpecialPowerModuleData *d = static_cast<RA3AddToLiftSpecialPowerModuleData *>(md);
		bindRA3SpecialPowerBaseData(src.spBase, d);
		d->m_liftLinkId = src.liftLinkId;
		d->m_storeLinkId = src.storeLinkId;
		d->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		if (!src.oclName.empty() && TheRA3ObjectCreationListStore) d->m_ocl = TheRA3ObjectCreationListStore->findObjectCreationList(src.oclName.c_str());
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_FLING_STORED:
	{
		RA3FlingStoredSpecialPowerModuleData *d = static_cast<RA3FlingStoredSpecialPowerModuleData *>(md);
		bindRA3SpecialPowerBaseData(src.spBase, d);
		d->m_liftLinkId = src.liftLinkId;
		d->m_storeLinkId = src.storeLinkId;
		d->m_minVelocity = SageBinaryBinder::iniQuantizeNum(src.minVelocity);
		d->m_maxVelocity = SageBinaryBinder::iniQuantizeNum(src.maxVelocity);
		for (const auto &om : src.objectMap)
			d->m_objectMap.emplace_back(om.first.c_str(), om.second.c_str());
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_LURE_OBJECTS:
	{
		RA3LureObjectsUpdateModuleData *d = static_cast<RA3LureObjectsUpdateModuleData *>(md);
		d->m_linkId = src.lureLinkId;
		d->m_guardRadiusMaxSqr = SageBinaryBinder::iniQuantizeNum(src.guardRadiusMaxSqr);
		d->m_guardAttackRange = SageBinaryBinder::iniQuantizeNum(src.guardAttackRange);
		d->m_updateRate = src.updateRateRaw;
		for (const std::string &gs : src.guardStatus)
			d->m_guardStatus.push_back(AsciiString(gs.c_str()));
		if (!src.guardMarkerObject.empty()) d->m_guardMarkerObject = src.guardMarkerObject.c_str();
		for (const auto &go : src.guardOffsets)
		{
			Coord3D c;
			c.x = SageBinaryBinder::iniQuantizeNum(go.x);
			c.y = SageBinaryBinder::iniQuantizeNum(go.y);
			c.z = SageBinaryBinder::iniQuantizeNum(go.z);
			d->m_guardOffsets.push_back(c);
		}
		if (!src.disabledTypesToProcess.empty())
			bindBitFlagsTokens(src.disabledTypesToProcess, d->m_disabledTypesToProcess);
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_ADD_TO_LURE:
	{
		RA3AddToLureSpecialPowerModuleData *d = static_cast<RA3AddToLureSpecialPowerModuleData *>(md);
		bindRA3SpecialPowerBaseData(src.spBase, d);
		d->m_lureLinkId = src.lureLinkId;
		d->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		if (!src.oclName.empty() && TheRA3ObjectCreationListStore) d->m_ocl = TheRA3ObjectCreationListStore->findObjectCreationList(src.oclName.c_str());
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_REACTION_FX:
	{
		RA3ReactionFXOnDamageModuleData *d = static_cast<RA3ReactionFXOnDamageModuleData *>(md);
		for (const auto &tr : src.reactionTriggers)
		{
			RA3ReactionFXOnDamageModuleData::TriggerEntry e;
			e.isHealing = tr.isHealing ? TRUE : FALSE;
			e.percentDamagedThreshold = tr.threshold;
			e.cooldownFrames = tr.cooldownFrames;
			e.resetTimerWhenBlocked = tr.resetTimer ? TRUE : FALSE;
			if (!tr.voice.empty()) e.voiceName = tr.voice.c_str();
			if (!tr.sound.empty()) e.soundName = tr.sound.c_str();
			if (!tr.sourceFilter.empty() && tr.sourceFilter != "ALL") e.sourceFilter.parseString(tr.sourceFilter.c_str());	// (ALL: it has none)
			d->m_triggers.push_back(std::move(e));
		}
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_GATE_OPEN_CLOSE:
	{
		RA3GateOpenAndCloseBehaviorModuleData *d = static_cast<RA3GateOpenAndCloseBehaviorModuleData *>(md);
		d->m_resetFrames = src.resetFrames;
		d->m_percentOpenForPathing = SageBinaryBinder::iniQuantizeNum(src.percentOpenForPathing);
		d->m_openByDefault = src.openByDefault ? TRUE : FALSE;
		d->m_repelCollidingUnits = src.repelCollidingUnits ? TRUE : FALSE;
		if (!src.soundOpeningLoop.empty()) d->m_soundOpeningLoop = src.soundOpeningLoop.c_str();
		if (!src.soundClosingLoop.empty()) d->m_soundClosingLoop = src.soundClosingLoop.c_str();
		if (!src.soundFinishedOpen.empty()) d->m_soundFinishedOpen = src.soundFinishedOpen.c_str();
		if (!src.soundFinishedClose.empty()) d->m_soundFinishedClose = src.soundFinishedClose.c_str();
		if (!src.geometriesForOpen.empty()) assignAsciiVec(src.geometriesForOpen, d->m_geometriesForOpen);
		if (!src.geometriesForClosed.empty()) assignAsciiVec(src.geometriesForClosed, d->m_geometriesForClosed);
		if (!src.shapeNames.empty()) assignAsciiVec(src.shapeNames, d->m_shapeNames);
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_ENABLE_DYNAMICS_COLLIDE:
	{
		RA3EnableDynamicsCollideModuleData *d = static_cast<RA3EnableDynamicsCollideModuleData *>(md);
		d->m_weight = SageBinaryBinder::iniQuantizeNum(src.weight);
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_DAMAGE_DYNAMICS_COLLIDE:
	{
		RA3DamageDynamicsCollideModuleData *d = static_cast<RA3DamageDynamicsCollideModuleData *>(md);
		d->m_maxMagnitude = SageBinaryBinder::iniQuantizeNum(src.maxMagnitude);
		d->m_damageAmount = SageBinaryBinder::iniQuantizeNum(src.damageAmount);
		d->m_damageRadius = SageBinaryBinder::iniQuantizeNum(src.damageRadius);
		if (!src.damageType.empty())
		{
			const int dt = indexInList(src.damageType.c_str(), DamageTypeFlags::getBitNames());
			if (dt >= 0) d->m_damageType = (DamageType)dt;
		}
		if (!src.deathType.empty())
		{
			const int dth = indexInList(src.deathType.c_str(), kBinderDeathNames);
			if (dth >= 0) d->m_deathType = (DeathType)dth;
		}
		d->m_killSelfOnImpact = src.killSelfOnImpact ? TRUE : FALSE;
		if (!src.damageFilter.empty()) d->m_damageFilter.parseString(src.damageFilter.c_str());
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_AUDIO_DYNAMICS_COLLIDE:
	{
		RA3AudioDynamicsCollideModuleData *d = static_cast<RA3AudioDynamicsCollideModuleData *>(md);
		d->m_minImpactVelocity = SageBinaryBinder::iniQuantizeNum(src.minImpactVelocity);
		for (const auto &sb : src.soundBands)
		{
			RA3AudioDynamicsCollideModuleData::SoundBand b;
			b.minMagSqr = sb.minMagSqr;
			b.maxMagSqr = sb.maxMagSqr;
			b.soundName = sb.sound.c_str();
			d->m_soundBands.push_back(std::move(b));
		}
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_SPAWN_CRATE:
	{
		RA3SpawnCrateUpdateModuleData *d = static_cast<RA3SpawnCrateUpdateModuleData *>(md);
		d->m_maxCrates = src.maxCrates;
		d->m_createFrequency = SageBinaryBinder::msToFramesDuration(src.createFrequencyMs);
		d->m_crateLifetime = SageBinaryBinder::msToFramesDuration(src.crateLifetimeMs);
		d->m_mapExclusionMargin = SageBinaryBinder::iniQuantizeNum(src.mapExclusionMargin);
		d->m_blockingUnitRange = SageBinaryBinder::iniQuantizeNum(src.blockingUnitRange);
		d->m_blockingStartRange = SageBinaryBinder::iniQuantizeNum(src.blockingStartRange);
		d->m_deleteExpiredCrates = src.deleteExpiredCrates ? TRUE : FALSE;
		for (const std::string &cn : src.crateList)
			d->m_crateList.push_back(AsciiString(cn.c_str()));
		if (!src.blockingFilter.empty()) d->m_blockingFilter.parseString(src.blockingFilter.c_str());
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_DISTRIBUTE_ENERGY:
	{
		RA3DistributeEnergyBehaviorModuleData *d = static_cast<RA3DistributeEnergyBehaviorModuleData *>(md);
		d->m_comradePercentage = SageBinaryBinder::iniQuantizeNum(src.comradePercentagePct) / 100.0f;
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_SELECTIVE_VISIBILITY:
	{
		RA3SelectiveVisibilityBehaviorModuleData *d = static_cast<RA3SelectiveVisibilityBehaviorModuleData *>(md);
		d->m_allowedMask = src.allowedMask;
		d->m_updateRate = SageBinaryBinder::msToFramesDuration(src.updateRateMs);
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_UNIT_VISION:
	{
		RA3UnitVisionBehaviorModuleData *d = static_cast<RA3UnitVisionBehaviorModuleData *>(md);
		d->m_updateRate = src.unitVisionFrames > 0 ? src.unitVisionFrames : SageBinaryBinder::msToFramesDuration(src.updateRateMs);
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_ACTIVATE_POWER_ON_CREATE:
	{
		RA3ActivatePowerOnCreateModuleData *d = static_cast<RA3ActivatePowerOnCreateModuleData *>(md);
		std::istringstream powers(src.activateSpecialPower);
		for (std::string power; powers >> power;)
			if (const RA3SpecialPowerTemplate *found = findRA3SpecialPowerForBind(power))
				d->m_specialPowerTemplates.push_back(found);
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_RUN_OFF_MAP:
	{
		RA3RunOffMapBehaviorModuleData *d = static_cast<RA3RunOffMapBehaviorModuleData *>(md);
		d->m_requiresSpecificTrigger = src.requiresSpecificTrigger ? TRUE : FALSE;
		if (!src.waypointName.empty()) d->m_waypointName = src.waypointName.c_str();
		d->m_dieOnMap = src.dieOnMap ? TRUE : FALSE;
		d->m_flyingOffMap = src.flyingOffMap ? TRUE : FALSE;
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_SET_LOCO_SPEED:
	{
		RA3SetLocomotorSpeedUpdateModuleData *d = static_cast<RA3SetLocomotorSpeedUpdateModuleData *>(md);
		d->m_type = src.locoType;
		d->m_speedToSet = SageBinaryBinder::iniQuantizeNum(src.speedToSet);
		d->m_deltaPerUpdate = SageBinaryBinder::iniQuantizeNum(src.deltaPerUpdate);
		d->m_otherScaredScanRangeMultiplier = SageBinaryBinder::iniQuantizeNum(src.otherScaredMultiplier);
		d->m_range = SageBinaryBinder::iniQuantizeNum(src.locoRange);
		d->m_updatePeriod = SageBinaryBinder::msToFramesDuration(src.updatePeriodMs);
		if (src.hasVisionArc) d->m_visionArc = SageBinaryBinder::degToRad(src.visionArcDeg);
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_HEAL_CRATE:
	{
		if (className == "RA3HealCrateCollide" || className == "CC3HealCrateCollide")
		{
			RA3HealCrateCollideModuleData *d = static_cast<RA3HealCrateCollideModuleData *>(md);
			bindRA3CrateBaseData(src, d);
			d->m_range = SageBinaryBinder::iniQuantizeNum(src.healRange);
			if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		}
		else
		{
			CrateCollideModuleData *d = static_cast<CrateCollideModuleData *>(md);
			bindZHCrateBaseData(src, d);
		}
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_MONEY_CRATE:
	{
		if (className == "RA3MoneyCrateCollide" || className == "CC3MoneyCrateCollide")
		{
			RA3MoneyCrateCollideModuleData *d = static_cast<RA3MoneyCrateCollideModuleData *>(md);
			bindRA3CrateBaseData(src, d);
			d->m_moneyProvided = src.moneyProvided;
		}
		else
		{
			MoneyCrateCollideModuleData *d = static_cast<MoneyCrateCollideModuleData *>(md);
			bindZHCrateBaseData(src, d);
			d->m_moneyProvided = src.moneyProvided;
		}
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_VETERANCY_CRATE:
	{
		if (className == "RA3VeterancyCrateCollide" || className == "CC3VeterancyCrateCollide")
		{
			RA3VeterancyCrateCollideModuleData *d = static_cast<RA3VeterancyCrateCollideModuleData *>(md);
			bindRA3CrateBaseData(src, d);
			d->m_rangeOfEffect = src.vetEffectRange;
			d->m_addsOwnerVeterancy = src.addsOwnerVeterancy ? TRUE : FALSE;
			d->m_isPilot = src.isPilot ? TRUE : FALSE;
			d->m_affectsUpToLevel = src.affectsUpToLevel;
		}
		else
		{
			VeterancyCrateCollideModuleData *d = static_cast<VeterancyCrateCollideModuleData *>(md);
			bindZHCrateBaseData(src, d);
			d->m_rangeOfEffect = src.vetEffectRange;
			d->m_addsOwnerVeterancy = src.addsOwnerVeterancy ? TRUE : FALSE;
			d->m_isPilot = src.isPilot ? TRUE : FALSE;
		}
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_UNIT_CRATE:
	{
		if (className == "RA3UnitCrateCollide" || className == "CC3UnitCrateCollide")
		{
			RA3UnitCrateCollideModuleData *d = static_cast<RA3UnitCrateCollideModuleData *>(md);
			bindRA3CrateBaseData(src, d);
			d->m_unitCount = src.unitCount;
			if (!src.unitName.empty()) d->m_unitType = src.unitName.c_str();
		}
		else
		{
			UnitCrateCollideModuleData *d = static_cast<UnitCrateCollideModuleData *>(md);
			bindZHCrateBaseData(src, d);
			d->m_unitCount = src.unitCount;
			if (!src.unitName.empty()) d->m_unitType = src.unitName.c_str();
		}
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_SALVAGE_CRATE:
	{
		if (className == "RA3SalvageCrateCollide" || className == "CC3SalvageCrateCollide")
		{
			RA3SalvageCrateCollideModuleData *d = static_cast<RA3SalvageCrateCollideModuleData *>(md);
			bindRA3CrateBaseData(src, d);
			d->m_weaponChance = SageBinaryBinder::iniQuantizeNum(src.weaponChancePct) / 100.0f;
			d->m_levelChance = SageBinaryBinder::iniQuantizeNum(src.levelChancePct) / 100.0f;
			d->m_moneyChance = SageBinaryBinder::iniQuantizeNum(src.moneyChancePct) / 100.0f;
			d->m_minimumMoney = src.minMoney;
			d->m_maximumMoney = src.maxMoney;
			d->m_levelUpRadius = SageBinaryBinder::iniQuantizeNum(src.levelUpRadius);
			d->m_allowAIPickup = src.allowAIPickup ? TRUE : FALSE;
			d->m_anyUnitPickup = src.ra3AnyUnitPickup ? TRUE : FALSE;
		}
		else
		{
			SalvageCrateCollideModuleData *d = static_cast<SalvageCrateCollideModuleData *>(md);
			bindZHCrateBaseData(src, d);
			d->m_weaponChance = SageBinaryBinder::iniQuantizeNum(src.weaponChancePct) / 100.0f;
			d->m_levelChance = SageBinaryBinder::iniQuantizeNum(src.levelChancePct) / 100.0f;
			d->m_moneyChance = SageBinaryBinder::iniQuantizeNum(src.moneyChancePct) / 100.0f;
			d->m_minimumMoney = src.minMoney;
			d->m_maximumMoney = src.maxMoney;
		}
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_SHROUD_CRATE:
	{
		if (className == "CC3ShroudCrateCollide")
		{
			CC3ShroudCrateCollideModuleData *d = static_cast<CC3ShroudCrateCollideModuleData *>(md);
			bindRA3CrateBaseData(src, d);
		}
		else
		{
			CrateCollideModuleData *d = static_cast<CrateCollideModuleData *>(md);
			bindZHCrateBaseData(src, d);
		}
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_RA3_BASE_CRATE:
	{
		RA3CrateCollideModuleData *d = static_cast<RA3CrateCollideModuleData *>(md);
		bindRA3CrateBaseData(src, d);
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_ATTRIBUTE_CRATE:
	{
		RA3AttributeCrateCollideModuleData *d = static_cast<RA3AttributeCrateCollideModuleData *>(md);
		bindRA3CrateBaseData(src, d);
		if (!src.attributeModifier.empty()) d->m_attributeModifier = src.attributeModifier.c_str();
		d->m_applyToSelf = src.applyToSelf ? TRUE : FALSE;
		break;
	}
	case Sage::BinaryPart5AndCrateSpec::P5C_RA3_RANDOM_CRATE:
	{
		RA3RandomCrateCollideModuleData *d = static_cast<RA3RandomCrateCollideModuleData *>(md);
		bindRA3CrateBaseData(src, d);
		d->m_allowAIPickup = src.allowAIPickup ? TRUE : FALSE;
		d->m_attrChance = SageBinaryBinder::iniQuantizeNum(src.attrCrateChance);
		d->m_unitChance = SageBinaryBinder::iniQuantizeNum(src.unitCrateChance);
		d->m_bombChance = SageBinaryBinder::iniQuantizeNum(src.bombCrateChance);
		d->m_healChance = SageBinaryBinder::iniQuantizeNum(src.healCrateChance);
		d->m_moneyChance = SageBinaryBinder::iniQuantizeNum(src.moneyCrateChance);
		d->m_shroudChance = SageBinaryBinder::iniQuantizeNum(src.shroudCrateChance);
		d->m_vetChance = SageBinaryBinder::iniQuantizeNum(src.vetCrateChance);
		for (const std::string &rt : src.randomTemplates)
			d->m_randomTemplates.push_back(AsciiString(rt.c_str()));
		break;
	}
	default:
		break;
	}
}

void bindRA3PowerDroneIntelData(const Sage::BinaryRA3PowerDroneIntelSpec &src, ModuleData *md)
{
	switch (src.subKind)
	{
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_DIE_ON_PRODUCER_DEATH:
	{
		RA3DieOnProducerDeathModuleData *d = static_cast<RA3DieOnProducerDeathModuleData *>(md);
		d->m_dieOnProducerDisabled = src.dieOnProducerDisabled ? TRUE : FALSE;
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_SLAVED_UPDATE:
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_SPAWNED_SLAVE_UPDATE:
	{
		RA3SlavedUpdateModuleData *d = static_cast<RA3SlavedUpdateModuleData *>(md);
		d->m_leashRange = SageBinaryBinder::iniQuantizeNum(src.leashRange);
		d->m_guardMaxRange = SageBinaryBinder::iniQuantizeNum(src.guardMaxRange);
		d->m_guardWanderRange = SageBinaryBinder::iniQuantizeNum(src.guardWanderRange);
		d->m_attackRange = SageBinaryBinder::iniQuantizeNum(src.attackRange);
		d->m_dieOnMastersDeath = src.dieOnMastersDeath ? TRUE : FALSE;
		if (!src.dieOnMastersDeathDamageType.empty())
		{
			const Int bit = DamageTypeFlags::getSingleBitFromName(src.dieOnMastersDeathDamageType.c_str());
			if (bit >= 0)
				d->m_dieOnMastersDeathDamageType = (DamageType)bit;
		}
		if (!src.dieOnMastersDeathType.empty())
		{
			const int dt = indexInList(src.dieOnMastersDeathType.c_str(), kBinderDeathNames);
			if (dt >= 0)
				d->m_dieOnMastersDeathType = (DeathType)dt;
		}
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_SLAVE_WATCHER:
	{
		RA3SlaveWatcherModuleData *d = static_cast<RA3SlaveWatcherModuleData *>(md);
		for (const std::string &u : src.removeUpgrades) d->m_removeUpgrades.push_back(AsciiString(u.c_str()));
		d->m_letSlaveLive = src.letSlaveLive ? TRUE : FALSE;
		d->m_forceSameTeam = src.forceSameTeam ? TRUE : FALSE;
		d->m_watchingSpawnedSlave = src.watchingSpawnedSlave ? TRUE : FALSE;
		for (const std::string &s : src.requiredStatus) d->m_requiredStatus.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.forbiddenStatus) d->m_forbiddenStatus.push_back(AsciiString(s.c_str()));
		if (src.hasRA3LetSlaveLive) d->m_ra3LetSlaveLive = src.ra3LetSlaveLive ? TRUE : FALSE;
		d->m_ra3ShareUpgrades = src.ra3ShareUpgrades ? TRUE : FALSE;
		for (const std::string &u : src.ra3GrantUpgrades) d->m_ra3GrantUpgrades.push_back(AsciiString(u.c_str()));
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_PASSIVE_AREA_EFFECT:
	{
		RA3PassiveAreaEffectModuleData *d = static_cast<RA3PassiveAreaEffectModuleData *>(md);
		d->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
		d->m_pointsPerSecond = SageBinaryBinder::iniQuantizeNum(src.pointsPerSecond);
		if (src.hasPercentPerSecond) d->m_percentPerSecond = SageBinaryBinder::iniQuantizeNum(src.percentPerSecondPct) / 100.0f;
		if (src.hasRA3PercentRaw) d->m_ra3PercentRaw = SageBinaryBinder::iniQuantizeNum(src.ra3PercentRaw);
		d->m_maxBeneficiaries = src.maxBeneficiaries;
		d->m_affectAttached = src.affectAttached ? TRUE : FALSE;
		d->m_woundedOnly = src.woundedOnly ? TRUE : FALSE;
		d->m_nonStackable = src.nonStackable ? TRUE : FALSE;
		d->m_affectContained = src.affectContained ? TRUE : FALSE;
		if (src.hasAffectUnderAttack) d->m_affectUnderAttack = src.affectUnderAttack ? TRUE : FALSE;
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		if (!src.secondFilter.empty()) d->m_containerFilter.parseString(src.secondFilter.c_str());
		for (const std::string &s : src.requiredStatus) d->m_requiredStatus.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.forbiddenStatus) d->m_forbiddenStatus.push_back(AsciiString(s.c_str()));
		if (!src.fxName.empty() && TheSageFXListStore) d->m_healFX = TheSageFXListStore->findFXList(src.fxName.c_str());
		if (!src.disabledTypes.empty()) bindBitFlagsTokens(src.disabledTypes, d->m_disabledTypesToProcess);
		if (src.hasSurveyDelayFrames) d->m_surveyDelayFrames = src.surveyDelayFrames;
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_ASSIGN_SLAVES_POWER:
	{
		RA3SpecialPowerModuleData *d = static_cast<RA3SpecialPowerModuleData *>(md);
		bindRA3SpecialPowerBaseData(src.spBase, d);
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_BOMBARD_AREA:
	{
		RA3BombardAreaUpdateModuleData *d = static_cast<RA3BombardAreaUpdateModuleData *>(md);
		if (!src.weaponName.empty()) d->m_weaponName = src.weaponName.c_str();
		d->m_maxShots = src.maxShots;
		if (src.hasDelayMin) d->m_delayMin = SageBinaryBinder::msToFramesDuration(src.delayMinMs);
		if (src.hasDelayMax) d->m_delayMax = SageBinaryBinder::msToFramesDuration(src.delayMaxMs);
		d->m_spreadMin = SageBinaryBinder::iniQuantizeNum(src.spreadMin);
		d->m_spreadMax = SageBinaryBinder::iniQuantizeNum(src.spreadMax);
		if (src.hasRA3DelayFramesMin) d->m_ra3DelayLo = src.ra3DelayFramesMin;
		if (src.hasRA3DelayFramesMax) d->m_ra3DelayHi = src.ra3DelayFramesMax;
		d->m_ra3UsePlayerStore = src.ra3UsePlayerStore ? TRUE : FALSE;
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_SUCK_UP_OBJECTS:
	{
		RA3SuckUpObjectsUpdateModuleData *d = static_cast<RA3SuckUpObjectsUpdateModuleData *>(md);
		if (src.hasInitialDelay) d->m_initialDelay = SageBinaryBinder::msToFramesDuration(src.initialDelayMs);
		if (src.hasDuration) d->m_duration = SageBinaryBinder::msToFramesDuration(src.durationMs);
		d->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
		d->m_deathHeight = SageBinaryBinder::iniQuantizeNum(src.deathHeight);
		d->m_liftVelocity = SageBinaryBinder::iniQuantizeNum(src.liftVelocity);
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_SQUEEZE_FLING:
	{
		RA3SqueezeFlingUpdateModuleData *d = static_cast<RA3SqueezeFlingUpdateModuleData *>(md);
		if (src.hasDelayBetweenVictims) d->m_delayBetweenVictims = SageBinaryBinder::msToFramesDuration(src.delayBetweenVictimsMs);
		d->m_effectDistance = SageBinaryBinder::iniQuantizeNum(src.effectDistance);
		d->m_gatherAcceleration = SageBinaryBinder::iniQuantizeNum(src.gatherAcceleration);
		d->m_heightOffGround = SageBinaryBinder::iniQuantizeNum(src.heightOffGround);
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		if (src.hasRA3ScanTime) d->m_ra3ScanTime = SageBinaryBinder::iniQuantizeNum(src.ra3ScanTime);
		if (src.hasRA3DelayTime) d->m_ra3DelayTime = SageBinaryBinder::iniQuantizeNum(src.ra3DelayTime);
		if (!src.secondFilter.empty()) d->m_ra3KillFilter.parseString(src.secondFilter.c_str());
		if (!src.ra3ArmTemplate.empty()) d->m_ra3ArmTemplate = src.ra3ArmTemplate.c_str();
		if (src.hasRA3ModelLength) d->m_ra3ModelLength = SageBinaryBinder::iniQuantizeNum(src.ra3ModelLength);
		if (!src.ra3VictimShader.empty()) d->m_ra3VictimShader = src.ra3VictimShader.c_str();
		for (const auto &pb : src.ra3Particles)
		{
			RA3SqueezeFlingUpdateModuleData::RA3ParticleBonePair p;
			p.srcBone = pb.srcBone.c_str();
			p.dstBone = pb.dstBone.c_str();
			p.particleSys = pb.particleSys.c_str();
			d->m_ra3Particles.push_back(std::move(p));
		}
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_DESTROY_OBJECTS:
	{
		RA3DestroyObjectsUpdateModuleData *d = static_cast<RA3DestroyObjectsUpdateModuleData *>(md);
		d->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_STRAFE_AREA:
	{
		RA3StrafeAreaUpdateModuleData *d = static_cast<RA3StrafeAreaUpdateModuleData *>(md);
		if (!src.weaponName.empty()) d->m_weaponName = src.weaponName.c_str();
		d->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
		d->m_preattackDistance = SageBinaryBinder::iniQuantizeNum(src.preattackDistance);
		d->m_useTargetChooser = src.useTargetChooser ? TRUE : FALSE;
		if (!src.secondFilter.empty()) d->m_chooserFilter.parseString(src.secondFilter.c_str());
		d->m_randomPositionOnOverflow = src.randomPositionOnOverflow ? TRUE : FALSE;
		d->m_ra3FleeStraightAhead = src.ra3FleeStraightAhead ? TRUE : FALSE;
		d->m_ra3MinRadius = SageBinaryBinder::iniQuantizeNum(src.ra3MinRadius);
		d->m_ra3DivingFloor = SageBinaryBinder::iniQuantizeNum(src.ra3DivingFloor);
		d->m_ra3JitterOffset = SageBinaryBinder::iniQuantizeNum(src.ra3JitterOffset);
		d->m_ra3CannotIdle = src.ra3CannotIdle ? TRUE : FALSE;
		d->m_ra3IntoTallBuildings = src.ra3IntoTallBuildings ? TRUE : FALSE;
		d->m_ra3ShotsPerFrame = src.ra3ShotsPerFrame;
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_STRAFE_CHOOSER:
	{
		RA3StrafeChooserModuleData *d = static_cast<RA3StrafeChooserModuleData *>(md);
		d->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
		d->m_maxAttacks = src.maxAttacksPerTarget;
		d->m_overflowRandom = src.randomPositionOnOverflow ? TRUE : FALSE;
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_LINE_SEGMENT_DAMAGE:
	{
		RA3LineSegmentDamageUpdateModuleData *d = static_cast<RA3LineSegmentDamageUpdateModuleData *>(md);
		if (src.hasNodeLifetime) d->m_nodeLifetime = SageBinaryBinder::msToFramesDuration(src.nodeLifetimeMs);
		if (src.hasDamageInterval) d->m_damageInterval = SageBinaryBinder::msToFramesDuration(src.damageIntervalMs);
		d->m_distance = SageBinaryBinder::iniQuantizeNum(src.distance);
		d->m_damage = SageBinaryBinder::iniQuantizeNum(src.damage);
		if (!src.damageType.empty())
		{
			const Int bit = DamageTypeFlags::getSingleBitFromName(src.damageType.c_str());
			if (bit >= 0) d->m_damageType = (DamageType)bit;
		}
		if (!src.deathType.empty())
		{
			const int dth = indexInList(src.deathType.c_str(), kBinderDeathNames);
			if (dth >= 0) d->m_deathType = (DeathType)dth;
		}
		d->m_tolerance = SageBinaryBinder::iniQuantizeNum(src.tolerance);
		d->m_maxHeight = SageBinaryBinder::iniQuantizeNum(src.maxHeight);
		for (const std::string &s : src.forbiddenDamageStatus) d->m_forbiddenDamageStatus.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.requiredStatus) d->m_requiredStatus.push_back(AsciiString(s.c_str()));
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		if (!src.fxName.empty() && TheSageFXListStore) d->m_nodeFX = TheSageFXListStore->findFXList(src.fxName.c_str());
		if (!src.weaponName.empty() && TheWeaponStore) d->m_weapon = TheWeaponStore->findWeaponTemplate(AsciiString(src.weaponName.c_str()));
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_ATTR_MOD_AURA:
	{
		RA3AttributeModifierAuraUpdateModuleData *d = static_cast<RA3AttributeModifierAuraUpdateModuleData *>(md);
		if (!src.modifier.empty()) d->m_modifier = src.modifier.c_str();
		if (src.hasRefreshDelay) d->m_refreshDelay = SageBinaryBinder::msToFramesDuration(src.refreshDelayMs);
		d->m_range = SageBinaryBinder::iniQuantizeNum(src.radius);
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		d->m_allowSelf = src.allowSelf ? TRUE : FALSE;
		if (src.hasAllowPowerWhenAttacking) d->m_allowPowerWhenAttacking = src.allowPowerWhenAttacking ? TRUE : FALSE;
		d->m_ra3ContainedOnly = src.ra3ContainedOnly ? TRUE : FALSE;
		d->m_ra3AttacheeOnly = src.ra3AttacheeOnly ? TRUE : FALSE;
		d->m_ra3HordeMembersOnly = src.ra3HordeMembersOnly ? TRUE : FALSE;
		if (!src.ra3RequiredStatus.empty()) assignAsciiVec(src.ra3RequiredStatus, d->m_ra3RequiredStatus);
		d->m_ra3RunWhileDead = src.ra3RunWhileDead ? TRUE : FALSE;
		if (src.hasRA3MaxActiveRank) d->m_ra3MaxActiveRank = src.ra3MaxActiveRank;
		d->m_ra3AntiCategory = src.ra3AntiCategory;
		if (src.hasRA3RefreshSeconds) d->m_ra3RefreshSeconds = SageBinaryBinder::iniQuantizeNum(src.ra3RefreshSeconds);
		d->m_ra3ShowDebugCircle = src.ra3ShowDebugCircle ? TRUE : FALSE;
		d->m_startsActive = src.auraStartsActive ? TRUE : FALSE;
		if (!src.auraStartsActive)
			bindRA3UpgradeMuxData(src.auraMux, d->m_upgradeMuxData);
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_GATHER_EJECT:
	{
		RA3GatherEjectUpdateModuleData *d = static_cast<RA3GatherEjectUpdateModuleData *>(md);
		if (src.hasDuration) d->m_lifetime = SageBinaryBinder::msToFramesDuration(src.durationMs);
		d->m_slots = src.slots;
		if (src.hasScanTime) d->m_scanTime = SageBinaryBinder::msToFramesDuration(src.scanTimeMs);
		d->m_heightOffGround = SageBinaryBinder::iniQuantizeNum(src.heightOffGround);
		d->m_effectDistance = SageBinaryBinder::iniQuantizeNum(src.effectDistance);
		d->m_liftOffGroundDistance = SageBinaryBinder::iniQuantizeNum(src.liftOffGroundDistance);
		d->m_gatherAcceleration = SageBinaryBinder::iniQuantizeNum(src.gatherAcceleration);
		if (src.hasRotationSpeed)
		{
			d->m_rotationSpeed.x = SageBinaryBinder::iniQuantizeNum(src.rotX);
			d->m_rotationSpeed.y = SageBinaryBinder::iniQuantizeNum(src.rotY);
			d->m_rotationSpeed.z = SageBinaryBinder::iniQuantizeNum(src.rotZ);
		}
		if (src.hasUnitSpacing)
		{
			d->m_unitSpacing.x = SageBinaryBinder::iniQuantizeNum(src.spaceX);
			d->m_unitSpacing.y = SageBinaryBinder::iniQuantizeNum(src.spaceY);
			d->m_unitSpacing.z = SageBinaryBinder::iniQuantizeNum(src.spaceZ);
		}
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_ENCLOSE_UPDATE:
	{
		RA3EncloseUpdateModuleData *d = static_cast<RA3EncloseUpdateModuleData *>(md);
		d->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
		if (!src.fxName.empty() && TheSageFXListStore) d->m_hitFX = TheSageFXListStore->findFXList(src.fxName.c_str());
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		if (src.hasRA3RingInnerRadius) d->m_ra3RingInnerRadius = SageBinaryBinder::iniQuantizeNum(src.ra3RingInnerRadius);
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_MONITOR_SP_TIMER:
	{
		RA3MonitorSpecialPowerTimerUpdateModuleData *d = static_cast<RA3MonitorSpecialPowerTimerUpdateModuleData *>(md);
		if (!src.specialPowerName.empty())
			d->m_specialPower = findRA3SpecialPowerForBind(src.specialPowerName);
		if (!src.modelConditionNames.empty())
			bindBitFlagsTokens(src.modelConditionNames, d->m_readyCondition);
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_CAPTURE_AND_GIVE_UPGRADE:
	{
		RA3CaptureAndGiveUpgradeModuleData *d = static_cast<RA3CaptureAndGiveUpgradeModuleData *>(md);
		d->m_allies = src.unificationAllies ? TRUE : FALSE;
		for (const auto &gr : src.upgradeGrants)
		{
			RA3CaptureAndGiveUpgradeModuleData::Grant g;
			g.count = gr.first;
			g.upgrade = gr.second.c_str();
			d->m_grants.push_back(std::move(g));
		}
		break;
	}
	case Sage::BinaryRA3PowerDroneIntelSpec::PDI_MONITOR_CONDITION:
	{
		RA3MonitorConditionUpdateModuleData *d = static_cast<RA3MonitorConditionUpdateModuleData *>(md);
		if (!src.modelConditionNames.empty())
			bindBitFlagsTokens(src.modelConditionNames, d->m_conditions);
		if (src.hasPreDelay) d->m_preDelay = SageBinaryBinder::msToFramesDuration(src.preDelayMs);
		if (src.hasPostDelay) d->m_postDelay = SageBinaryBinder::msToFramesDuration(src.postDelayMs);
		d->m_dumpOre = src.dumpOre ? TRUE : FALSE;
		if (!src.oclName.empty() && TheRA3ObjectCreationListStore) d->m_ocl = TheRA3ObjectCreationListStore->findObjectCreationList(src.oclName.c_str());
		for (const std::string &lo : src.laterObjects)
			d->m_laterObjects.push_back(AsciiString(lo.c_str()));
		break;
	}
	default:
		break;
	}
}

void bindRA3CombatAbilityData(const Sage::BinaryRA3CombatAbilitySpec &src, ModuleData *md)
{
	switch (src.subKind)
	{
	case Sage::BinaryRA3CombatAbilitySpec::RCA_FIRE_WEAPON:
	{
		RA3FireWeaponUpdateModuleData *d = static_cast<RA3FireWeaponUpdateModuleData *>(md);
		for (const auto &ns : src.fireWeaponNuggets)
		{
			RA3FireWeaponUpdateModuleData::Nugget n;
			n.weaponName = ns.weaponName.c_str();
			n.initialDelay = ns.initialDelayMs > 0 ? SageBinaryBinder::msToFramesDuration(ns.initialDelayMs) : 0u;
			n.initialDelayR4 = ns.hasInitialDelayR4 ? (ns.initialDelayR4Ms > 0 ? SageBinaryBinder::msToFramesDuration(ns.initialDelayR4Ms) : 0u) : ~0u;
			n.interval = ns.intervalMs > 0 ? SageBinaryBinder::msToFramesDuration(ns.intervalMs) : 1u;
			n.oneShot = ns.oneShot ? TRUE : FALSE;
			d->m_nuggets.push_back(std::move(n));
		}
		if (!src.weaponName.empty()) d->m_weaponName = src.weaponName.c_str();
		if (src.hasInitialDelay) d->m_initialDelay = SageBinaryBinder::msToFramesDuration(src.initialDelayMs);
		if (src.hasInitialDelayR4) d->m_initialDelayR4 = SageBinaryBinder::msToFramesDuration(src.initialDelayR4Ms);
		if (src.hasInterval) d->m_interval = SageBinaryBinder::msToFramesDuration(src.intervalMs);
		d->m_oneShot = src.oneShot ? TRUE : FALSE;
		d->m_aliveOnly = src.aliveOnly ? TRUE : FALSE;
		for (const std::string &s : src.requiredStatus) d->m_requiredStatus.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.forbiddenStatus) d->m_forbiddenStatus.push_back(AsciiString(s.c_str()));
		for (const std::string &tok : src.activeWhenDisabled)
		{
			const char *t = _stricmp(tok.c_str(), "USER_PARALYZED") != 0 ? tok.c_str() :
				RA3ObjectExtension::userParalyzed() == DISABLED_SUBDUED ? "SUBDUED" : "PARALYZED";
			AsciiString name("DISABLED_");
			name.concat(t);
			Int bit = DisabledMaskType::getSingleBitFromName(name.str());
			if (bit < 0) bit = DisabledMaskType::getSingleBitFromName(t);
			if (bit >= 0) d->m_activeWhenDisabled.set(bit);
		}
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_WEAPON_SCATTER:
	{
		RA3WeaponScatterEffectUpdateModuleData *d = static_cast<RA3WeaponScatterEffectUpdateModuleData *>(md);
		if (!src.weaponName.empty()) d->m_weaponName = src.weaponName.c_str();
		d->m_amount = src.amount;
		if (src.hasDelay) d->m_delay = SageBinaryBinder::msToFramesDuration(src.delayMs);
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		d->m_ra3Scatter3D = src.ra3Scatter3D ? TRUE : FALSE;
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_LASER_SCATTER:
	{
		RA3LaserScatterUpdateModuleData *d = static_cast<RA3LaserScatterUpdateModuleData *>(md);
		if (src.hasLaserLifetime) d->m_laserLifetime = RA3LaserScatterUpdate::ownNodes() ? RA3LaserScatterUpdate::lifetimeFrames(src.laserLifetimeMs) : SageBinaryBinder::msToFramesDuration(src.laserLifetimeMs);
		if (src.hasGroundWidthMultiplier) d->m_groundWidthMultiplier = SageBinaryBinder::iniQuantizeNum(src.groundWidthMultiplierPct) / 100.0f;
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_MOVEMENT_ABILITY:
	{
		RA3MovementSpecialPowerModuleData *d = static_cast<RA3MovementSpecialPowerModuleData *>(md);
		bindRA3SpecialPowerBaseData(src.spBase, &d->m_spData);
		d->m_spData.m_updateModuleStartsAttack = TRUE;
		if (!src.specialPowerTemplate.empty() && d->m_spData.m_specialPowerTemplate == nullptr)
			d->m_spData.m_specialPowerTemplate = findRA3SpecialPowerForBind(src.specialPowerTemplate);
		d->m_targeted = src.targeted ? TRUE : FALSE;
		if (src.hasDuration) d->m_duration = SageBinaryBinder::msToFramesDuration(src.durationMs);
		if (src.hasBusyOnExit) d->m_busyOnExit = SageBinaryBinder::msToFramesDuration(src.busyOnExitMs);
		if (!src.modelConditions.empty()) bindBitFlagsTokens(src.modelConditions, d->m_conditions);
		for (const std::string &s : src.statuses) d->m_statuses.push_back(AsciiString(s.c_str()));
		if (!src.locomotorSet.empty())
			d->m_locomotorSet = indexInList(src.locomotorSet.c_str(), kBinderLocomotorSetNames);
		if (src.hasCollisionBounceHeight) d->m_ra3BounceHeight = src.collisionBounceHeight;
		if (src.hasCollisionBounceDistance) d->m_ra3BounceDistance = src.collisionBounceDistance;
		if (src.hasCollisionBounceSpeedScalar) d->m_ra3BounceSpeedScalar = src.collisionBounceSpeedScalar;
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_ATTACH:
	case Sage::BinaryRA3CombatAbilitySpec::RCA_MONEY_GAIN_ATTACH:
	{
		static const struct { const char *name; UnsignedInt bit; } kAttachFlags[] = {
			{ "ONE_ATTACH_PER_PARENT", RA3AttachUpdateModuleData::ONE_ATTACH_PER_PARENT },
			{ "STICK_TO_PARENT", RA3AttachUpdateModuleData::STICK_TO_PARENT },
			{ "DIE_WHEN_PARENT_HAS_FORBIDDEN_STATUS", RA3AttachUpdateModuleData::DIE_WHEN_PARENT_HAS_FORBIDDEN_STATUS },
			{ "DIE_WHEN_PARENT_DIES_FROM_NOT_ME", RA3AttachUpdateModuleData::DIE_WHEN_PARENT_DIES_FROM_NOT_ME },
			{ "DETACH_WHEN_PARENT_UNMANNED", RA3AttachUpdateModuleData::DETACH_WHEN_PARENT_UNMANNED },
			{ "MOVE_ORDER_FORCES_DETACH", RA3AttachUpdateModuleData::MOVE_ORDER_FORCES_DETACH },
			{ "DETACH_WHEN_IDLE", RA3AttachUpdateModuleData::DETACH_WHEN_IDLE },
			{ "DETACH_WHEN_PARENT_HEALED", RA3AttachUpdateModuleData::DETACH_WHEN_PARENT_HEALED },
			{ "PARENT_MUST_BE_FULL_HEALTH_TO_DETACH", RA3AttachUpdateModuleData::PARENT_MUST_BE_FULL_HEALTH_TO_DETACH },
			{ "DETACH_WHEN_PARENT_OUT_OF_SLAVE_RANGE", RA3AttachUpdateModuleData::DETACH_WHEN_PARENT_OUT_OF_SLAVE_RANGE },
			{ "FIND_BEST_PARENT", RA3AttachUpdateModuleData::FIND_BEST_PARENT },
			{ "SCAN_FOR_NEW_PARENT_WHEN_DETACHED", RA3AttachUpdateModuleData::SCAN_FOR_NEW_PARENT_WHEN_DETACHED },
			{ "UNCONTAINED_ONLY", RA3AttachUpdateModuleData::UNCONTAINED_ONLY },
			{ "USE_GEOMETRY", RA3AttachUpdateModuleData::USE_GEOMETRY },
			{ "TELEPORT", RA3AttachUpdateModuleData::TELEPORT },
		};
		RA3AttachUpdateModuleData *d = static_cast<RA3AttachUpdateModuleData *>(md);
		for (const std::string &s : src.parentStatus) d->m_parentStatus.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.attachedStatus) d->m_attachedStatus.push_back(AsciiString(s.c_str()));
		for (const std::string &cn : src.attachedConditions)
		{
			if (_stricmp(cn.c_str(), "HIDDEN") == 0)
				d->m_hidden = TRUE;
			const Int bit = ModelConditionFlags::getSingleBitFromName(cn.c_str());
			if (bit >= 0)
				d->m_attachedConditions.set(bit);
		}
		for (const std::string &s : src.forbiddenParentStatus) d->m_forbiddenParentStatus.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.ignoreForbiddenParentStatus) d->m_ignoreForbiddenParentStatus.push_back(AsciiString(s.c_str()));
		if (!src.attachFlags.empty())
		{
			UnsignedInt flg = 0;
			for (const std::string &fn : src.attachFlags)
				for (size_t i = 0; i < ARRAY_SIZE(kAttachFlags); ++i)
					if (_stricmp(fn.c_str(), kAttachFlags[i].name) == 0)
						flg |= kAttachFlags[i].bit;
			d->m_flags = flg;
		}
		if (!src.fxName.empty() && TheSageFXListStore) d->m_attachFX = TheSageFXListStore->findFXList(src.fxName.c_str());
		if (!src.secondFXName.empty() && TheSageFXListStore) d->m_detachFX = TheSageFXListStore->findFXList(src.secondFXName.c_str());
		for (const std::string &s : src.parentStatusAttached) d->m_parentStatusAttached.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.parentStatusToPrefer) d->m_parentStatusToPrefer.push_back(AsciiString(s.c_str()));
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		d->m_range = SageBinaryBinder::iniQuantizeNum(src.range);
		if (src.hasCloseEnoughRange) d->m_closeEnoughRange = SageBinaryBinder::iniQuantizeNum(src.closeEnoughRange);
		if (src.hasInitialDelay) d->m_initialAttachDelay = SageBinaryBinder::msToFramesDuration(src.initialDelayMs);
		if (src.hasIdleScanDelay)
		{
			d->m_idleScanDelay = (UnsignedInt)ceilf(ConvertDurationFromMsecsToFrames((Real)src.idleScanDelayMs));
			const UnsignedInt cut = (UnsignedInt)ConvertDurationFromMsecsToFrames((Real)src.idleScanDelayMs);
			d->m_ra3IdleScanFrames = cut > 0 ? cut : 1u;
		}
		if (src.subKind == Sage::BinaryRA3CombatAbilitySpec::RCA_MONEY_GAIN_ATTACH)
		{
			RA3MoneyGainAttachUpdateModuleData *mg = static_cast<RA3MoneyGainAttachUpdateModuleData *>(md);
			if (src.hasMoneyOnParentDeath) mg->m_moneyOnParentDeath = SageBinaryBinder::iniQuantizeNum(src.moneyOnParentDeathPct) / 100.0f;
			for (const std::string &s : src.moneyRequiredStatus) mg->m_moneyRequiredStatus.push_back(AsciiString(s.c_str()));
			for (const std::string &s : src.moneyForbiddenStatus) mg->m_moneyForbiddenStatus.push_back(AsciiString(s.c_str()));
		}
		if (!src.weaponName.empty() && TheWeaponStore) d->m_specialWeapon = TheWeaponStore->findWeaponTemplate(AsciiString(src.weaponName.c_str()));
		for (const std::string &s : src.fireConditionsOnParent) d->m_fireConditionsOnParent.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.preventEnteringStatusOnParent) d->m_preventEnteringStatusOnParent.push_back(AsciiString(s.c_str()));
		d->m_allowTriggerOnAllies = src.allowTriggerOnAllies ? TRUE : FALSE;
		for (const std::string &s : src.ra3LeechModifiers) d->m_ra3LeechModifiers.push_back(AsciiString(s.c_str()));
		if (src.hasRA3Flags)
		{
			d->m_ra3Flags = src.ra3Flags;
			d->m_ra3HasFlags = TRUE;
		}
		if (src.hasRA3NotLeechDamage) d->m_ra3NotLeechDamage = parseDamageTypeFlagsSpec(src.ra3NotLeechDamageSpec);
		if (src.hasRA3NotLeechDeath) d->m_ra3NotLeechDeath = parseDeathTypeFlagsSpec(src.ra3NotLeechDeathSpec);
		for (const std::string &s : src.ra3ParentStatusToCopy) d->m_ra3ParentStatusToCopy.push_back(AsciiString(s.c_str()));
		if (!src.ra3ParentDeathType.empty())
		{
			const int dt = indexInList(src.ra3ParentDeathType.c_str(), kBinderDeathNames);
			if (dt >= 0) d->m_ra3ParentDeath = (DeathType)dt;
		}
		if (!src.ra3ForbiddenDeathType.empty())
		{
			const int dt = indexInList(src.ra3ForbiddenDeathType.c_str(), kBinderDeathNames);
			if (dt >= 0) d->m_ra3ForbiddenDeath = (DeathType)dt;
		}
		for (const std::string &s : src.ra3NoDieIfStatus) d->m_ra3NoDieIfStatus.push_back(AsciiString(s.c_str()));
		d->m_ra3BounceFrames = src.ra3BounceFrames;
		d->m_ra3BounceAmount = SageBinaryBinder::iniQuantizeNum(src.ra3BounceAmount);
		if (!src.ra3SourceId.empty()) d->m_ra3SourceId = src.ra3SourceId.c_str();
		if (!src.attachBone.empty()) d->m_rauAttachBone = src.attachBone.c_str();
		if (!src.ra3ParentOwnerAttachEva.empty()) d->m_ra3ParentOwnerAttachEva = src.ra3ParentOwnerAttachEva.c_str();
		if (!src.ra3ParentAllyAttachEva.empty()) d->m_ra3ParentAllyAttachEva = src.ra3ParentAllyAttachEva.c_str();
		if (!src.ra3ParentEnemyAttachEva.empty()) d->m_ra3ParentEnemyAttachEva = src.ra3ParentEnemyAttachEva.c_str();
		if (!src.ra3ParentOwnerDiedEva.empty()) d->m_ra3ParentOwnerDiedEva = src.ra3ParentOwnerDiedEva.c_str();
		if (!src.ra3ParentAllyDiedEva.empty()) d->m_ra3ParentAllyDiedEva = src.ra3ParentAllyDiedEva.c_str();
		if (!src.ra3ParentEnemyDiedEva.empty()) d->m_ra3ParentEnemyDiedEva = src.ra3ParentEnemyDiedEva.c_str();
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_EJECT_PASSENGERS:
	{
		RA3EjectPassengersUpdateModuleData *d = static_cast<RA3EjectPassengersUpdateModuleData *>(md);
		if (!src.specialPowerTemplate.empty())
			d->m_specialPowerTemplate = findRA3SpecialPowerForBind(src.specialPowerTemplate);
		if (src.hasStartAbilityRange) d->setRange(SageBinaryBinder::iniQuantizeNum(src.startAbilityRange));
		if (src.hasTimePerPassenger) d->m_timePerPassenger = SageBinaryBinder::msToFramesDuration(src.timePerPassengerMs);
		d->m_speed = SageBinaryBinder::iniQuantizeNum(src.speed);
		d->m_height = SageBinaryBinder::iniQuantizeNum(src.height);
		d->m_apexHeight = SageBinaryBinder::iniQuantizeNum(src.apexHeight);
		d->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
		if (!src.fxName.empty() && TheSageFXListStore) d->m_ejectionFX = TheSageFXListStore->findFXList(src.fxName.c_str());
		if (!src.boneName.empty()) d->m_ejectionBoneName = src.boneName.c_str();
		if (src.hasCoordOffset)
		{
			d->m_ejectionBoneOffset.x = SageBinaryBinder::iniQuantizeNum(src.offX);
			d->m_ejectionBoneOffset.y = SageBinaryBinder::iniQuantizeNum(src.offY);
			d->m_ejectionBoneOffset.z = SageBinaryBinder::iniQuantizeNum(src.offZ);
		}
		d->m_runOffMapWhenDone = src.runOffMapWhenDone ? TRUE : FALSE;
		d->m_ignoreTargetLocation = src.ignoreTargetLocation ? TRUE : FALSE;
		if (!src.abilityOptionBits.empty()) bindAbilityOptions(src.abilityOptionBits, d->m_abilityOptions);
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_STORE_CURRENT_STATE:
	{
		RA3StoreCurrentStateUpdateModuleData *d = static_cast<RA3StoreCurrentStateUpdateModuleData *>(md);
		if (!src.ra3SourceId.empty()) d->m_sourceId = src.ra3SourceId.c_str();
		if (src.hasSnapshotInterval) d->m_interval = SageBinaryBinder::msToFramesDuration(src.snapshotIntervalMs);
		if (src.hasSnapshotInterval) d->m_sleepSeconds = (Real)src.snapshotIntervalMs / 1000.0f;
		if (src.hasSnapshotIntervalR4) d->m_intervalR4 = SageBinaryBinder::msToFramesDuration(src.snapshotIntervalR4Ms);
		if (src.hasMaxTime) d->m_maxTime = SageBinaryBinder::msToFramesDuration(src.maxTimeMs);
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_RECONSTITUTE_STATE:
	{
		RA3ReconstituteStateSpecialAbilityModuleData *d = static_cast<RA3ReconstituteStateSpecialAbilityModuleData *>(md);
		if (!src.specialPowerTemplate.empty())
			d->m_specialPowerTemplate = findRA3SpecialPowerForBind(src.specialPowerTemplate);
		if (!src.updateModuleId.empty()) d->m_updateModuleId = src.updateModuleId.c_str();
		if (src.hasTimeStepsBack) d->m_stepsBack = SageBinaryBinder::msToFramesDuration(src.timeStepsBackMs);
		if (!src.fxName.empty() && TheSageFXListStore) d->m_leaveFX = TheSageFXListStore->findFXList(src.fxName.c_str());
		if (!src.secondFXName.empty() && TheSageFXListStore) d->m_returnFX = TheSageFXListStore->findFXList(src.secondFXName.c_str());
		if (!src.modifier.empty()) d->m_modifier = src.modifier.c_str();
		if (!src.abilityOptionBits.empty()) bindAbilityOptions(src.abilityOptionBits, d->m_abilityOptions);
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_LIFT_OBJECT:
	{
		RA3LiftObjectUpdateModuleData *d = static_cast<RA3LiftObjectUpdateModuleData *>(md);
		d->m_linkId = src.linkId;
		d->m_liftVelocity = SageBinaryBinder::iniQuantizeNum(src.liftVelocity);
		d->m_maxElevation = SageBinaryBinder::iniQuantizeNum(src.maxElevation);
		if (src.hasMaxTimeLifted) d->m_maxTimeLifted = SageBinaryBinder::msToFramesDuration(src.maxTimeLiftedMs);
		if (src.hasTimeIncrement) d->m_timeIncrement = ConvertDurationFromMsecsToFrames(SageBinaryBinder::iniQuantizeNum(src.timeIncrementMs));
		if (src.hasCrusherModifiesVelocity) d->m_crusherModifiesVelocity = src.crusherModifiesVelocity ? TRUE : FALSE;
		d->m_maxStructureShakeVelocity = SageBinaryBinder::iniQuantizeNum(src.maxStructureShakeVelocity);
		if (!src.weaponName.empty() && TheWeaponStore) d->m_airplaneCrashWeapon = TheWeaponStore->findWeaponTemplate(AsciiString(src.weaponName.c_str()));
		if (!src.secondWeaponName.empty() && TheWeaponStore) d->m_softLandingWeapon = TheWeaponStore->findWeaponTemplate(AsciiString(src.secondWeaponName.c_str()));
		d->m_shakeIntensity = SageBinaryBinder::iniQuantizeNum(src.shakeIntensity);
		if (src.hasShakeRadius) d->m_shakeRadius = SageBinaryBinder::iniQuantizeNum(src.shakeRadius);
		if (src.hasRotationSpeed) d->m_rotationSpeed = SageBinaryBinder::iniQuantizeNum(src.rotationSpeed);
		for (const auto &msf : src.modelStateFilters)
		{
			const Int bit = ModelConditionFlags::getSingleBitFromName(msf.first.c_str());
			if (bit >= 0)
			{
				RA3LiftObjectUpdateModuleData::ModelStateEntry e;
				e.m_condition = (ModelConditionFlagType)bit;
				if (!msf.second.empty()) e.m_filter.parseString(msf.second.c_str());
				d->m_modelStates.push_back(std::move(e));
			}
		}
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_SELF_PROJECTILE:
		break;
	case Sage::BinaryRA3CombatAbilitySpec::RCA_GRAPPLING_HOOK:
	{
		RA3GrapplingHookUpdateModuleData *d = static_cast<RA3GrapplingHookUpdateModuleData *>(md);
		d->m_pullRate = SageBinaryBinder::iniQuantizeNum(src.pullRate);
		if (!src.weaponName.empty() && TheWeaponStore) d->m_singleFire = TheWeaponStore->findWeaponTemplate(AsciiString(src.weaponName.c_str()));
		if (!src.secondWeaponName.empty() && TheWeaponStore) d->m_continuousFire = TheWeaponStore->findWeaponTemplate(AsciiString(src.secondWeaponName.c_str()));
		if (src.hasInterval) d->m_continuousDelay = SageBinaryBinder::msToFramesDuration(src.intervalMs);
		for (const std::string &s : src.requiredStatus) d->m_requiredStatus.push_back(AsciiString(s.c_str()));
		if (!src.keepAliveFilter.empty()) d->m_keepAliveFilter.parseString(src.keepAliveFilter.c_str());
		if (src.hasMinBounceDelay) d->m_minBounceDelay = src.minBounceDelaySec;
		if (src.hasMaxBounceDelay) d->m_maxBounceDelay = src.maxBounceDelaySec;
		if (src.hasBouncePercentage) d->m_bouncePercentage = src.bouncePercentage;
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_DISGUISE:
	{
		RA3SpecialDisguiseUpdateModuleData *d = static_cast<RA3SpecialDisguiseUpdateModuleData *>(md);
		if (!src.specialPowerTemplate.empty())
			d->m_specialPowerTemplate = findRA3SpecialPowerForBind(src.specialPowerTemplate);
		if (src.hasInitialDelay) d->m_unpackTime = SageBinaryBinder::msToFramesDuration(src.initialDelayMs);
		if (!src.unpackSound.empty()) d->m_unpackSound = src.unpackSound.c_str();
		d->m_faceTarget = src.faceTarget ? TRUE : FALSE;
		if (!src.propDisguise.empty()) d->m_propDisguise = src.propDisguise.c_str();
		d->m_propScanRadius = SageBinaryBinder::iniQuantizeNum(src.propScanRadius);
		for (const auto &td : src.terrainDisguise)
			d->m_terrainDisguise.push_back(std::make_pair(td.first, AsciiString(td.second.c_str())));
		if (src.hasDelay) d->m_autoDelay = SageBinaryBinder::msToFramesDuration(src.delayMs);
		for (const std::string &s : src.forbiddenStatus) d->m_preventStatus.push_back(AsciiString(s.c_str()));
		if (!src.fxName.empty() && TheSageFXListStore)
			d->m_disguiseFX = TheSageFXListStore->findFXList(src.fxName.c_str());
		if (src.hasFriendlyOpacityMin)
			d->m_friendlyOpacityMin = SageBinaryBinder::iniQuantizeNum(src.friendlyOpacityMinPct) / 100.0f;
		if (src.hasDisguiseTransition)
			d->m_disguiseTransitionFrames = SageBinaryBinder::msToFramesDuration(src.disguiseTransitionMs);
		if (src.hasDisguiseRevealTransition)
			d->m_disguiseRevealTransitionFrames = SageBinaryBinder::msToFramesDuration(src.disguiseRevealTransitionMs);
		if (src.hasRA3DisguiseInstant)
			d->m_disguiseInstant = src.ra3DisguiseInstant ? TRUE : FALSE;
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_INVISIBILITY_BROADCAST:
	{
		RA3InvisibilityBroadcastUpdateModuleData *d = static_cast<RA3InvisibilityBroadcastUpdateModuleData *>(md);
		d->m_range = SageBinaryBinder::iniQuantizeNum(src.range);
		if (src.hasInterval) d->m_period = SageBinaryBinder::msToFramesDuration(src.intervalMs);
		d->m_affectsSelf = src.affectsSelf ? TRUE : FALSE;
		d->m_invisibilityTemplate = src.invisibilityTemplate.c_str();
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		for (const std::string &s : src.requiredStatus) d->m_requiredStatus.push_back(AsciiString(s.c_str()));
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_LINEAR_DAMAGE:
	{
		RA3LinearDamageUpdateModuleData *d = static_cast<RA3LinearDamageUpdateModuleData *>(md);
		d->m_rawSpeed = SageBinaryBinder::iniQuantizeNum(src.rawSpeed);
		d->m_startOffset = SageBinaryBinder::iniQuantizeNum(src.startOffset);
		d->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
		d->m_length = SageBinaryBinder::iniQuantizeNum(src.length);
		if (src.hasVelocitySpeed) d->m_speed = SageBinaryBinder::velocityToPerFrame(src.velocitySpeedPerSec);
		if (src.hasFollowTerrain) d->m_followTerrain = src.followTerrain ? TRUE : FALSE;
		if (!src.weaponName.empty() && TheWeaponStore) d->m_sweepWeapon = TheWeaponStore->findWeaponTemplate(AsciiString(src.weaponName.c_str()));
		if (!src.fxName.empty() && TheSageFXListStore) d->m_sweepFX = TheSageFXListStore->findFXList(src.fxName.c_str());
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		if (!src.secondFilter.empty()) d->m_blockingFilter.parseString(src.secondFilter.c_str());
		d->m_locomotorNoWater = src.sweepLocomotorNoWater ? TRUE : FALSE;
		for (const std::string &s : src.requiredStatus) d->m_requiredStatus.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.forbiddenStatus) d->m_forbiddenStatus.push_back(AsciiString(s.c_str()));
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_CIRCULAR_DAMAGE:
	{
		RA3CircularDamageUpdateModuleData *d = static_cast<RA3CircularDamageUpdateModuleData *>(md);
		d->m_maxRadius = SageBinaryBinder::iniQuantizeNum(src.maxRadius);
		d->m_arcDistance = SageBinaryBinder::iniQuantizeNum(src.arcDistance);
		if (src.hasFXTimeout) d->m_fxTimeout = SageBinaryBinder::msToFramesDuration(src.fxTimeoutMs);
		d->m_onlyOnWater = src.onlyOnWater ? TRUE : FALSE;
		if (!src.weaponName.empty() && TheWeaponStore) d->m_sweepWeapon = TheWeaponStore->findWeaponTemplate(AsciiString(src.weaponName.c_str()));
		if (!src.fxName.empty() && TheSageFXListStore) d->m_sweepFX = TheSageFXListStore->findFXList(src.fxName.c_str());
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		for (const std::string &s : src.requiredStatus) d->m_requiredStatus.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.forbiddenStatus) d->m_forbiddenStatus.push_back(AsciiString(s.c_str()));
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_LASER_STATE:
	case Sage::BinaryRA3CombatAbilitySpec::RCA_SWEEPING_LASER_STATE:
	case Sage::BinaryRA3CombatAbilitySpec::RCA_CONVERGING_LASER_STATE:
	{
		RA3LaserStateModuleData *d = static_cast<RA3LaserStateModuleData *>(md);
		d->m_laserId = src.laserId;
		if (!src.boneName.empty()) d->m_originBoneName = src.boneName.c_str();
		if (src.hasCoordOffset)
		{
			d->m_endOffset.x = SageBinaryBinder::iniQuantizeNum(src.offX);
			d->m_endOffset.y = SageBinaryBinder::iniQuantizeNum(src.offY);
			d->m_endOffset.z = SageBinaryBinder::iniQuantizeNum(src.offZ);
			d->m_hasEndOffset = TRUE;
		}
		for (const std::string &s : src.requiredStatus) d->m_requiredStatus.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.forbiddenStatus) d->m_forbiddenStatus.push_back(AsciiString(s.c_str()));
		if (src.subKind == Sage::BinaryRA3CombatAbilitySpec::RCA_SWEEPING_LASER_STATE)
		{
			RA3SweepingLaserStateModuleData *sd = static_cast<RA3SweepingLaserStateModuleData *>(md);
			sd->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
			sd->m_sweepOptions = src.sweepOptions;
			if (src.hasSweepAngle) sd->m_sweepAngle = SageBinaryBinder::degToRad(src.sweepAngleDeg);
			if (src.hasFollowTerrain) sd->m_followTerrain = src.followTerrain ? TRUE : FALSE;
			if (!src.fxName.empty() && TheSageFXListStore) sd->m_sweepFX = TheSageFXListStore->findFXList(src.fxName.c_str());
			if (!src.secondFXName.empty() && TheSageFXListStore) sd->m_veteranSweepFX = TheSageFXListStore->findFXList(src.secondFXName.c_str());
			if (src.hasFXTimeout) sd->m_sweepFXTimeout = SageBinaryBinder::msToFramesDuration(src.fxTimeoutMs);
			if (src.hasFXTimeout) sd->m_sweepFXTimeoutMs = src.fxTimeoutMs;
			if (!src.weaponName.empty() && TheWeaponStore) sd->m_sweepWeapon = TheWeaponStore->findWeaponTemplate(AsciiString(src.weaponName.c_str()));
		}
		else if (src.subKind == Sage::BinaryRA3CombatAbilitySpec::RCA_CONVERGING_LASER_STATE)
		{
			RA3ConvergingLaserStateModuleData *cd = static_cast<RA3ConvergingLaserStateModuleData *>(md);
			if (src.hasConvergingAngle) cd->m_convergingAngle = SageBinaryBinder::degToRad(src.convergingAngleDeg);
			if (src.hasAngleRotation) cd->m_angleRotation = SageBinaryBinder::degToRad(src.angleRotationDeg);
			cd->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
			if (!src.fxName.empty() && TheSageFXListStore) cd->m_sweepFX = TheSageFXListStore->findFXList(src.fxName.c_str());
			if (!src.secondFXName.empty() && TheSageFXListStore) cd->m_veteranSweepFX = TheSageFXListStore->findFXList(src.secondFXName.c_str());
			if (src.hasFXTimeout) cd->m_sweepFXTimeout = SageBinaryBinder::msToFramesDuration(src.fxTimeoutMs);
			if (!src.weaponName.empty() && TheWeaponStore) cd->m_sweepWeapon = TheWeaponStore->findWeaponTemplate(AsciiString(src.weaponName.c_str()));
			if (!src.modelConditions.empty()) bindBitFlagsTokens(src.modelConditions, cd->m_modelConditions);
			if (src.hasDuration) cd->m_lifetime = SageBinaryBinder::msToFramesDuration(src.durationMs);
		}
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_STREAM_STATE:
	{
		RA3StreamStateModuleData *d = static_cast<RA3StreamStateModuleData *>(md);
		d->m_streamId = src.streamId;
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_DAMAGE_SPHERE:
	{
		RA3DamageSphereUpdateModuleData *d = static_cast<RA3DamageSphereUpdateModuleData *>(md);
		d->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
		d->m_maxRadius = SageBinaryBinder::iniQuantizeNum(src.maxRadius);
		if (src.hasSphereUnpackTime) d->m_sphereUnpackTime = SageBinaryBinder::msToFramesDuration(src.sphereUnpackTimeMs);
		if (src.hasSphereDuration) d->m_sphereDuration = SageBinaryBinder::msToFramesDuration(src.sphereDurationMs);
		if (src.hasSphereScanInterval) d->m_sphereScanInterval = SageBinaryBinder::msToFramesDuration(src.sphereScanIntervalMs);
		d->m_sphereExpansionPerSec = SageBinaryBinder::iniQuantizeNum(src.sphereExpansionPerSec);
		if (!src.modelConditions.empty()) bindBitFlagsTokens(src.modelConditions, d->m_sphereUnpackConditions);
		if (!src.secondModelConditions.empty()) bindBitFlagsTokens(src.secondModelConditions, d->m_sphereActiveConditions);
		for (const std::string &s : src.sphereUnpackStatus) d->m_sphereUnpackStatus.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.sphereActiveStatus) d->m_sphereActiveStatus.push_back(AsciiString(s.c_str()));
		if (!src.weaponName.empty() && TheWeaponStore) d->m_sweepWeapon = TheWeaponStore->findWeaponTemplate(AsciiString(src.weaponName.c_str()));
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_SHIELD_SPHERE:
	case Sage::BinaryRA3CombatAbilitySpec::RCA_YURIKO_SHIELD_SPHERE:
	{
		RA3ShieldSphereUpdateModuleData *d = static_cast<RA3ShieldSphereUpdateModuleData *>(md);
		if (!src.specialPowerTemplate.empty())
			d->m_specialPowerTemplate = findRA3SpecialPowerForBind(src.specialPowerTemplate);
		d->m_radiusMin = SageBinaryBinder::iniQuantizeNum(src.radiusMin);
		d->m_radiusMax = SageBinaryBinder::iniQuantizeNum(src.radiusMax);
		if (src.hasDuration) d->m_duration = SageBinaryBinder::msToFramesDuration(src.durationMs);
		d->m_maxDamage = SageBinaryBinder::iniQuantizeNum(src.maxDamage);
		for (const std::string &s : src.notAbsorbed) d->m_notAbsorbed.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.statuses) d->m_status.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.modelConditions) d->m_modelConditions.push_back(AsciiString(s.c_str()));
		if (!src.boneName.empty()) d->m_shieldBone = src.boneName.c_str();
		d->m_shieldSize = SageBinaryBinder::iniQuantizeNum(src.shieldSize);
		d->m_alliesPass = src.alliesPass ? TRUE : FALSE;
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		if (!src.secondFilter.empty()) d->m_insideFilter.parseString(src.secondFilter.c_str());
		if (src.hasRA3DurationSeconds) d->m_ra3DurationSeconds = SageBinaryBinder::iniQuantizeNum(src.ra3DurationSeconds);
		if (src.hasRA3ScanFrequency) d->m_ra3ScanFrequency = SageBinaryBinder::iniQuantizeNum(src.ra3ScanFrequency);
		if (src.hasCoordOffset)
		{
			d->m_ra3Offset.x = SageBinaryBinder::iniQuantizeNum(src.offX);
			d->m_ra3Offset.y = SageBinaryBinder::iniQuantizeNum(src.offY);
			d->m_ra3Offset.z = SageBinaryBinder::iniQuantizeNum(src.offZ);
		}
		d->m_ra3InitiallyActive = src.ra3InitiallyActive ? TRUE : FALSE;
		if (src.subKind == Sage::BinaryRA3CombatAbilitySpec::RCA_YURIKO_SHIELD_SPHERE)
		{
			RA3YurikoShieldSphereUpdateModuleData *yd = static_cast<RA3YurikoShieldSphereUpdateModuleData *>(md);
			if (!src.fxName.empty() && TheSageFXListStore) yd->m_majorShieldHitFX = TheSageFXListStore->findFXList(src.fxName.c_str());
			if (!src.secondFXName.empty() && TheSageFXListStore) yd->m_minorShieldHitFX = TheSageFXListStore->findFXList(src.secondFXName.c_str());
			for (const std::string &s : src.minorShieldDamageTypes) yd->m_minorShieldDamageTypes.push_back(AsciiString(s.c_str()));
		}
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_MAGNETIC_EFFECT:
	{
		RA3MagneticEffectUpdateModuleData *d = static_cast<RA3MagneticEffectUpdateModuleData *>(md);
		d->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
		for (const std::string &s : src.requiredStatus) d->m_requiredStatus.push_back(AsciiString(s.c_str()));
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		if (!src.victimStatus.empty()) d->m_victimStatus = src.victimStatus.c_str();
		if (src.hasRA3MinPull) d->m_ra3MinPull = SageBinaryBinder::iniQuantizeNum(src.ra3MinPull);
		if (src.hasRA3MaxPull) d->m_ra3MaxPull = SageBinaryBinder::iniQuantizeNum(src.ra3MaxPull);
		if (!src.scalableDrawModuleId.empty()) d->m_ra3ScalableDrawModuleId = src.scalableDrawModuleId.c_str();
		if (!src.boneName.empty()) d->m_ra3ScaledBoneName = src.boneName.c_str();
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_PREMATURE_DISCHARGE:
	{
		RA3PrematureDischargeSpecialPowerModuleData *d = static_cast<RA3PrematureDischargeSpecialPowerModuleData *>(md);
		bindRA3SpecialPowerBaseData(src.spBase, d);
		if (!src.specialPowerTemplate.empty() && d->m_specialPowerTemplate == nullptr)
			d->m_specialPowerTemplate = findRA3SpecialPowerForBind(src.specialPowerTemplate);
		if (src.hasMinFraction) d->m_minFraction = SageBinaryBinder::iniQuantizeNum(src.minFractionPct) / 100.0f;
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_KILL_LISTENER:
	{
		RA3SecondaryObjectListenerModuleData *d = static_cast<RA3SecondaryObjectListenerModuleData *>(md);
		for (const auto &ke : src.killEntries)
		{
			RA3SecondaryObjectListenerModuleData::Entry e;
			e.upgrade = ke.first.c_str();
			e.filter = WeaponEffect::createFilterFromSageString(ke.second.c_str());
			d->m_entries.push_back(std::move(e));
		}
		for (const std::string &s : src.requiredStatus) d->m_requiredStatus.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.forbiddenStatus) d->m_forbiddenStatus.push_back(AsciiString(s.c_str()));
		d->m_flags = src.listenerFlags;
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_LOSE_HEALTH:
	{
		RA3LoseHealthUpdateModuleData *d = static_cast<RA3LoseHealthUpdateModuleData *>(md);
		d->m_damagePerSecond = SageBinaryBinder::iniQuantizeNum(src.damagePerSecond);
		if (!src.deathType.empty())
		{
			const int dt = indexInList(src.deathType.c_str(), kBinderDeathNames);
			if (dt >= 0) d->m_deathType = (DeathType)dt;
		}
		for (const std::string &s : src.requiredStatus) d->m_requiredStatus.push_back(AsciiString(s.c_str()));
		for (const std::string &s : src.forbiddenStatus) d->m_forbiddenStatus.push_back(AsciiString(s.c_str()));
		if (src.hasRA3HealthTrigger) d->m_ra3HealthTrigger = SageBinaryBinder::iniQuantizeNum(src.ra3HealthTrigger);
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_SECONDARY_DAMAGE_TRACKER:
	{
		RA3SecondaryDamageTrackerModuleData *d = static_cast<RA3SecondaryDamageTrackerModuleData *>(md);
		if (src.hasInterval) d->m_updateFrames = SageBinaryBinder::msToFramesDuration(src.intervalMs);
		d->m_dissipate = SageBinaryBinder::iniQuantizeNum(src.dissipateAmount);
		if (src.hasMaxDamageClamp) d->m_maxClamp = SageBinaryBinder::iniQuantizeNum(src.maxDamageClampPct) / 100.0f;
		d->m_color.red = SageBinaryBinder::iniQuantizeNum(src.tintColor[0]);
		d->m_color.green = SageBinaryBinder::iniQuantizeNum(src.tintColor[1]);
		d->m_color.blue = SageBinaryBinder::iniQuantizeNum(src.tintColor[2]);
		for (const auto &ef : src.sdtEffects)
		{
			RA3SecondaryDamageTrackerModuleData::Effect e;
			e.fraction = SageBinaryBinder::iniQuantizeNum(ef.fraction);
			if (!ef.modifier.empty()) e.modifier = ef.modifier.c_str();
			e.disable = ef.disable ? TRUE : FALSE;
			e.armor = ef.armor ? TRUE : FALSE;
			e.cancel = ef.cancel ? TRUE : FALSE;
			e.die = ef.die ? TRUE : FALSE;
			d->m_effects.push_back(std::move(e));
			std::stable_sort(d->m_effects.begin(), d->m_effects.end(),
				[](const RA3SecondaryDamageTrackerModuleData::Effect &a, const RA3SecondaryDamageTrackerModuleData::Effect &b) {
					return a.fraction < b.fraction;
				});
		}
		for (const std::string &s : src.forbiddenStatus) d->m_forbiddenStatus.push_back(AsciiString(s.c_str()));
		break;
	}
	case Sage::BinaryRA3CombatAbilitySpec::RCA_SPIDER_HOLE:
	{
		RA3SpiderHoleUpdateModuleData *d = static_cast<RA3SpiderHoleUpdateModuleData *>(md);
		d->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
		if (src.hasScanFrequency) d->m_scanFrames = SageBinaryBinder::msToFramesDuration(src.scanFrequencyMs);
		if (!src.filter.empty()) d->m_filter.parseString(src.filter.c_str());
		break;
	}
	default:
		break;
	}
}

/// the special powers over Red Alert 3's: their data from its stores; FALSE: not one of them
bool bindCC3Sage2Power(const Sage::BinaryCC3ModuleSpec &src, ModuleData *md)
{
	switch (src.subKind)
	{
	case Sage::BinaryCC3ModuleSpec::CC3_MOVE_AND_EVACUATE:
	case Sage::BinaryCC3ModuleSpec::CC3_TEMPORARY_OWNER:	// (its Filter: the power's template has it)
		bindRA3SpecialPowerBaseData(src.spBase, static_cast<RA3SpecialPowerModuleData *>(md));
		return true;
	case Sage::BinaryCC3ModuleSpec::CC3_HORDE_DISPATCH:
	{
		CC3HordeDispatchSpecialPowerModuleData *d = static_cast<CC3HordeDispatchSpecialPowerModuleData *>(md);
		bindRA3SpecialPowerBaseData(src.spBase, d);
		d->m_maxMembersToDispatchTo = src.maxMembersToDispatchTo;
		return true;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_DISPATCH:
	{
		RA3SpecialPowerDispatchSpecialPowerModuleData *d = static_cast<RA3SpecialPowerDispatchSpecialPowerModuleData *>(md);
		bindRA3SpecialPowerBaseData(src.spBase, d);
		for (const auto &dp : src.dispatchPowers)
			if (const RA3SpecialPowerTemplate *p = findRA3SpecialPowerForBind(dp.powerName))
				d->m_powers.push_back(p);
		return true;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_CREATE_AND_ENTER:
	{
		RA3OCLSpecialPowerModuleData *d = static_cast<RA3OCLSpecialPowerModuleData *>(md);
		bindRA3SpecialPowerBaseData(src.spBase, d);
		if (!src.defaultOCL.empty() && TheRA3ObjectCreationListStore)
			d->m_defaultOCL = TheRA3ObjectCreationListStore->findObjectCreationList(src.defaultOCL.c_str());
		if (src.createLocation == "CREATE_ABOVE_LOCATION")
			d->m_createLoc = RA3_OCL_CREATE_ABOVE_LOCATION;
		else if (src.createLocation == "CREATE_AT_LOCATION")
			d->m_createLoc = RA3_OCL_CREATE_AT_LOCATION;
		return true;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_SPAWN_HORDE_MEMBER:
	{
		CC3SpawnHordeMemberSpecialPowerModuleData *d = static_cast<CC3SpawnHordeMemberSpecialPowerModuleData *>(md);
		bindRA3SpecialPowerBaseData(src.spBase, d);
		d->m_allowBackwardsReformMovement = src.allowBackwardsReformMovement ? TRUE : FALSE;
		for (const auto &se : src.spawnHordeEntries)
		{
			CC3SpawnHordeMemberSpecialPowerModuleData::SpawnMemberEntry item;
			item.m_objectName = se.objectName.c_str();
			item.m_count = se.count;
			if (!se.grantUpgrade.empty())
				item.m_grantUpgradeOnSpawn = se.grantUpgrade.c_str();
			if (!se.spawnFX.empty())
				item.m_spawnFX = se.spawnFX.c_str();
			item.m_hasSpawnOffset = se.hasOffset ? TRUE : FALSE;
			if (se.hasOffset)
			{
				item.m_spawnOffset.x = SageBinaryBinder::iniQuantizeNum(se.offsetX);
				item.m_spawnOffset.y = SageBinaryBinder::iniQuantizeNum(se.offsetY);
			}
			item.m_spawnAtNextAvailableSpot = se.nextSpot ? TRUE : FALSE;
			d->m_spawnEntries.push_back(std::move(item));
		}
		return true;
	}
	default:
		return false;
	}
}

void bindCC3FamilyData(const Sage::BinaryCC3ModuleSpec &src, const std::string &className, ModuleData *md)
{
	if (className == "RA3TemporaryOwnerSpecialPower")
	{
		RA3TemporaryOwnerSpecialPowerModuleData *d = static_cast<RA3TemporaryOwnerSpecialPowerModuleData *>(md);
		bindRA3SpecialPowerBaseData(src.spBase, d);
		for (const std::string &s : src.slaveStatus)
			d->m_slaveStatus.push_back(AsciiString(s.c_str()));
		return;
	}
	if (bindCC3Sage2Power(src, md))
		return;
	switch (src.subKind)
	{
	case Sage::BinaryCC3ModuleSpec::CC3_CAPTURE:
	{
		RA3CaptureBehaviorModuleData *d = static_cast<RA3CaptureBehaviorModuleData *>(md);
		d->m_grantMoney = src.grantMoney;
		d->m_grantMoneyOneTime = src.grantMoneyOneTime ? TRUE : FALSE;
		if (!src.slavedCaptureObject.empty()) d->m_slaved = src.slavedCaptureObject.c_str();
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_TIBERIUM_FIELD:
		break;
	case Sage::BinaryCC3ModuleSpec::CC3_DISTRIBUTED_MONEY:
	{
		RA3DistributedMoneyModuleData *d = static_cast<RA3DistributedMoneyModuleData *>(md);
		d->m_capacity = src.capacity;
		if (src.hasOnDieSpawnPct) d->m_spill = SageBinaryBinder::iniQuantizeNum(src.onDieSpawnPct) / 100.0f;
		if (!src.redistributeOnDeathType.empty())
		{
			const int dt = indexInList(src.redistributeOnDeathType.c_str(), kBinderDeathNames);
			if (dt >= 0) d->m_redistributeOn = (DeathType)dt;
		}
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_FIND_COVER:
	{
		RA3FindCoverBehaviorModuleData *d = static_cast<RA3FindCoverBehaviorModuleData *>(md);
		d->m_range = SageBinaryBinder::iniQuantizeNum(src.coverScanRange);
		if (!src.coverModifier.empty()) d->m_modifier = src.coverModifier.c_str();
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_SUPPRESSION:
	{
		RA3SuppressionUpdateModuleData *d = static_cast<RA3SuppressionUpdateModuleData *>(md);
		d->m_suppressability = SageBinaryBinder::iniQuantizeNum(src.suppressability);
		if (src.hasUpdateDelay) d->m_updateDelay = SageBinaryBinder::msToFramesDuration(src.updateDelayMs);
		if (src.hasSuppressionDuration) d->m_suppressionDuration = SageBinaryBinder::msToFramesDuration(src.suppressionDurationMs);
		if (!src.suppressedModifier.empty()) d->m_suppressedModifier = src.suppressedModifier.c_str();
		if (!src.forceMoveModifier.empty()) d->m_forceMoveModifier = src.forceMoveModifier.c_str();
		if (!src.ignoreSuppressionStatus.empty())
			bindBitFlagsTokens(src.ignoreSuppressionStatus, d->m_ignoreStatus);
		assignAsciiVec(src.ignoreSuppressionStatusNames, d->m_ignoreStatusNames);
		d->m_ra3UpdateDelayR4 = src.ra3UpdateDelayR4;
		d->m_ra3SuppressionDurationR4 = src.ra3SuppressionDurationR4;
		if (!src.ra3SuppressedModifier.empty()) d->m_ra3SuppressedModifier = src.ra3SuppressedModifier.c_str();
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_TEMPORARY_OWNER:
		break;
	case Sage::BinaryCC3ModuleSpec::CC3_INVISIBILITY_UPDATE:
	{
		RA3InvisibilityUpdateModuleData *base = static_cast<RA3InvisibilityUpdateModuleData *>(md);
		if (!src.invisTemplate.empty()) base->m_invisibilityTemplate = src.invisTemplate.c_str();
		base->m_updatePeriodSeconds = SageBinaryBinder::iniQuantizeNum(src.invisUpdatePeriodSec);
		base->m_inverseRange = SageBinaryBinder::iniQuantizeNum(src.invisInverseRange);
		if (!src.filter.empty()) base->m_filter.parseString(src.filter.c_str());
		if (Sage::tiberiumGame() || className == "CC3InvisibilityUpdate")
		{
			CC3InvisibilityUpdateModuleData *d = static_cast<CC3InvisibilityUpdateModuleData *>(md);
			d->m_options = 0;
			for (const std::string &opt : src.invisOptions)
			{
				if (_stricmp(opt.c_str(), "STARTS_ACTIVE") == 0)
					d->m_options |= CC3InvisibilityUpdateModuleData::OPT_STARTS_ACTIVE;
				else if (_stricmp(opt.c_str(), "BROADCAST") == 0)
					d->m_options |= CC3InvisibilityUpdateModuleData::OPT_BROADCAST;
				else if (_stricmp(opt.c_str(), "BROADCAST_INVERSE") == 0)
					d->m_options |= CC3InvisibilityUpdateModuleData::OPT_BROADCAST_INVERSE;
			}
			d->m_broadcastRange = SageBinaryBinder::iniQuantizeNum(src.invisBroadcastRange);
			if (src.hasInvisOpacityMin) d->m_opacityMin = SageBinaryBinder::iniQuantizeNum(src.invisOpacityMinPct) / 100.0f;
			if (src.hasInvisOpacityMax) d->m_opacityMax = SageBinaryBinder::iniQuantizeNum(src.invisOpacityMaxPct) / 100.0f;
			if (src.hasInvisBroadcastFilter)
			{
				d->m_hasBroadcastFilter = TRUE;
				if (!src.invisBroadcastFilter.empty())
				{
					d->m_broadcastFilter.parseString(src.invisBroadcastFilter.c_str());
					d->m_broadcastFilter.setGameKindsAlways();
				}
			}
			for (const std::string &up : src.invisRequiresUpgrades)
				d->m_requiresUpgrades.push_back(AsciiString(up.c_str()));
			if (!src.invisNuggetName.empty())
				d->m_nugget.m_name = src.invisNuggetName.c_str();
			auto bindMC = [](const std::vector<std::string> &toks, ModelConditionFlags &dst)
			{
				dst.clear();
				for (const std::string &t : toks)
				{
					if (_stricmp(t.c_str(), "NONE") == 0)
						continue;
					const Int bit = ModelConditionFlags::getSingleBitFromName(t.c_str());
					if (bit >= 0)
						dst.set(bit, 1);
				}
			};
			if (src.hasInvisForbiddenConditions)
				bindMC(src.invisForbiddenConditions, d->m_nugget.m_forbiddenConditions);
			if (!src.invisForbiddenConditionExceptions.empty())
				bindMC(src.invisForbiddenConditionExceptions, d->m_nugget.m_forbiddenConditionExceptions);
			if (!src.invisForbiddenWeaponSets.empty())
			{
				d->m_nugget.m_forbiddenWeaponSets.clear();
				for (const std::string &t : src.invisForbiddenWeaponSets)
				{
					if (_stricmp(t.c_str(), "NONE") == 0)
						continue;
					const Int bit = WeaponSetFlags::getSingleBitFromName(t.c_str());
					if (bit >= 0)
						d->m_nugget.m_forbiddenWeaponSets.set(bit, 1);
				}
			}
			auto bindStatuses = [](const std::vector<std::string> &toks, std::vector<Int> &dst)
			{
				dst.clear();
				for (const std::string &t : toks)
				{
					if (_stricmp(t.c_str(), "NONE") == 0)
						continue;
					const Int idx = RA3WeaponStatuses::statusIndex(t.c_str());
					if (idx >= 0)
						dst.push_back(idx);
				}
			};
			if (src.hasInvisForbiddenStatus)
				bindStatuses(src.invisForbiddenStatus, d->m_nugget.m_forbiddenStatus);
			if (src.hasInvisHintDetectableStates)
				bindStatuses(src.invisHintDetectableStates, d->m_nugget.m_hintDetectableStates);
			if (!src.invisEnteringStealthFX.empty() && TheSageFXListStore)
				d->m_nugget.m_enteringStealthFX = TheSageFXListStore->findFXList(src.invisEnteringStealthFX.c_str());
			if (!src.invisLeavingStealthFX.empty() && TheSageFXListStore)
				d->m_nugget.m_leavingStealthFX = TheSageFXListStore->findFXList(src.invisLeavingStealthFX.c_str());
			d->m_nugget.m_noStealthForAttackWindow = SageBinaryBinder::iniQuantizeNum(src.invisNoStealthForAttackWindow);
			if (src.invisCamouflageDetectorOverride > 0.0f)
				d->m_nugget.m_camouflageDetectorOverride = SageBinaryBinder::iniQuantizeNum(src.invisCamouflageDetectorOverride);
			if (!src.invisType.empty())
				d->m_nugget.m_invisibilityType = (_stricmp(src.invisType.c_str(), "CAMOUFLAGE") == 0) ? 1 : 0;
			if (!src.invisNuggetOptions.empty())
			{
				d->m_nugget.m_options = 0;
				for (const std::string &opt : src.invisNuggetOptions)
				{
					if (_stricmp(opt.c_str(), "ALLOW_NEAR_TREES") == 0)
						d->m_nugget.m_options |= RA3InvisibilityTemplate::OPT_ALLOW_NEAR_TREES;
					else if (_stricmp(opt.c_str(), "DETECTED_BY_FRIENDLIES") == 0)
						d->m_nugget.m_options |= RA3InvisibilityTemplate::OPT_DETECTED_BY_FRIENDLIES;
					else if (_stricmp(opt.c_str(), "DISCONTINUE_WHEN_REVEALED") == 0)
						d->m_nugget.m_options |= RA3InvisibilityTemplate::OPT_DISCONTINUE_WHEN_REVEALED;
					else if (_stricmp(opt.c_str(), "UNTOGGLE_HIDDEN_WHEN_LEAVING_STEALTH") == 0)
						d->m_nugget.m_options |= RA3InvisibilityTemplate::OPT_UNTOGGLE_HIDDEN_WHEN_LEAVING_STEALTH;
				}
			}
		}
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_STRUCTURE_COLLAPSE:
	{
		CC3StructureCollapseUpdateModuleData *d = static_cast<CC3StructureCollapseUpdateModuleData *>(md);
		d->m_minCollapseDelay = src.scMinCollapseDelay;
		d->m_maxCollapseDelay = src.scMaxCollapseDelay;
		d->m_minBurstDelay = src.scMinBurstDelay;
		d->m_maxBurstDelay = src.scMaxBurstDelay;
		d->m_bigBurstFrequency = src.scBigBurstFrequency;
		d->m_collapseDamping = SageBinaryBinder::iniQuantizeNum(src.scCollapseDamping);
		d->m_maxShudder = SageBinaryBinder::iniQuantizeNum(src.scMaxShudder);
		d->m_collapseHeight = SageBinaryBinder::iniQuantizeNum(src.scCollapseHeight);
		if (!src.scCrushingWeapon.empty() && TheWeaponStore)
			d->m_crushingWeapon = TheWeaponStore->findWeaponTemplate(AsciiString(src.scCrushingWeapon.c_str()));
		static const char *const kCC3SCPhases[] = { "INITIAL", "DELAY", "BURST", "ALMOST_FINAL", "FINAL", nullptr };
		for (const auto &pe : src.scFXPhases)
		{
			const int ph = indexInList(pe.phase.c_str(), kCC3SCPhases);
			if (ph >= 0 && ph < CC3_SC_PHASE_COUNT)
			{
				for (const std::string &nm : pe.names)
					d->m_fxs[ph].push_back(TheSageFXListStore ? TheSageFXListStore->findFXList(nm.c_str()) : nullptr);
			}
		}
		for (const auto &pe : src.scOCLPhases)
		{
			const int ph = indexInList(pe.phase.c_str(), kCC3SCPhases);
			if (ph >= 0 && ph < CC3_SC_PHASE_COUNT)
			{
				for (const std::string &nm : pe.names)
					d->m_ocls[ph].push_back(TheRA3ObjectCreationListStore ? TheRA3ObjectCreationListStore->findObjectCreationList(nm.c_str()) : nullptr);
			}
		}
		if (src.scHasDieMux)
		{
			d->m_hasDieMux = TRUE;
			bindRA3DieMuxData(src.scDieMux, d->m_dieMuxData);
		}
		d->m_destroyObjectWhenDone = src.scDestroyObjectWhenDone ? TRUE : FALSE;
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_GETTING_BUILT:
	{
		CC3GettingBuiltBehaviorModuleData *d = static_cast<CC3GettingBuiltBehaviorModuleData *>(md);
		if (!src.gbWorkerTemplate.empty())
			d->m_workerTemplate = src.gbWorkerTemplate.c_str();
		if (!src.gbEvilWorkerTemplate.empty())
			d->m_evilWorkerTemplate = src.gbEvilWorkerTemplate.c_str();
		d->m_spawnTimerSeconds = SageBinaryBinder::iniQuantizeNum(src.gbSpawnTimerSec);
		if (!src.gbHealWeapon.empty() && TheWeaponStore)
			d->m_healWeapon = TheWeaponStore->findWeaponTemplate(AsciiString(src.gbHealWeapon.c_str()));
		d->m_rebuildTimeSeconds = SageBinaryBinder::iniQuantizeNum(src.gbRebuildTimeSec);
		d->m_disallowRebuildRange = SageBinaryBinder::iniQuantizeNum(src.gbDisallowRebuildRange);
		if (src.gbHasRebuildCostPct)
		{
			for (int i = 0; i < BODYDAMAGETYPE_COUNT; ++i)
				d->m_rebuildCostPercent[i] = SageBinaryBinder::iniQuantizeNum(src.gbRebuildCostPct[i]);
		}
		if (!src.gbSelfBuildingLoop.empty())
			d->m_selfBuildingLoop = src.gbSelfBuildingLoop.c_str();
		if (!src.gbSelfRepairFromDamageLoop.empty())
			d->m_selfRepairFromDamageLoop = src.gbSelfRepairFromDamageLoop.c_str();
		if (!src.gbSelfRepairFromRubbleLoop.empty())
			d->m_selfRepairFromRubbleLoop = src.gbSelfRepairFromRubbleLoop.c_str();
		if (src.gbHasDisallowRebuildFilter)
		{
			d->m_hasDisallowRebuildFilter = TRUE;
			if (!src.gbDisallowRebuildFilter.empty())
			{
				d->m_disallowRebuildFilter.parseString(src.gbDisallowRebuildFilter.c_str());
				d->m_disallowRebuildFilter.setGameKindsAlways();
			}
		}
		d->m_testFaction = src.gbTestFaction ? TRUE : FALSE;
		d->m_rebuildWhenDead = src.gbRebuildWhenDead ? TRUE : FALSE;
		d->m_useSpawnTimerWithoutWorker = src.gbUseSpawnTimerWithoutWorker ? TRUE : FALSE;
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_KEEP_OBJECT_DIE:
	{
		RA3KeepObjectDieModuleData *d = static_cast<RA3KeepObjectDieModuleData *>(md);
		d->m_collapsingTimeSeconds = SageBinaryBinder::iniQuantizeNum(src.kodCollapsingTimeSec);
		d->m_stayOnRadar = src.kodStayOnRadar ? TRUE : FALSE;
		bindRA3DieMuxData(src.kodDieMux, d->m_dieMuxData);
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_INITIATE_REPAIR_DIE:
	{
		RA3InitiateRepairDieModuleData *d = static_cast<RA3InitiateRepairDieModuleData *>(md);
		d->m_delayTimeSeconds = SageBinaryBinder::iniQuantizeNum(src.irdDelayTimeSec);
		if (!src.irdMasterDeadDieFX.empty() && TheSageFXListStore)
			d->m_masterDeadDieFX = TheSageFXListStore->findFXList(src.irdMasterDeadDieFX.c_str());
		d->m_repairInstant = src.irdRepairInstant ? TRUE : FALSE;
		if (!src.irdInstantRepairMC.empty() && _stricmp(src.irdInstantRepairMC.c_str(), "INVALID") != 0)
		{
			const Int bit = ModelConditionFlags::getSingleBitFromName(src.irdInstantRepairMC.c_str());
			d->m_instantRepairModelCondition = bit >= 0 ? (ModelConditionFlagType)bit : MODELCONDITION_INVALID;
		}
		d->m_instantRepairAnimDurationSeconds = SageBinaryBinder::iniQuantizeNum(src.irdInstantRepairAnimSec);
		if (src.irdHasDieMux)
		{
			d->m_hasDieMux = TRUE;
			bindRA3DieMuxData(src.irdDieMux, d->m_dieMuxData);
		}
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_GATHER_SLAVES_UPDATE:
	{
		RA3GatherSlavesUpdateModuleData *d = static_cast<RA3GatherSlavesUpdateModuleData *>(md);
		if (!src.gsuSlaveTemplate.empty())
			d->m_slaveTemplate = src.gsuSlaveTemplate.c_str();
		d->m_radius = SageBinaryBinder::iniQuantizeNum(src.gsuRadius);
		d->m_amount = src.gsuAmount;
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_COMPOSITE_STRUCTURE_INFO:
	{
		RA3CompositeStructureInfoModuleData *d = static_cast<RA3CompositeStructureInfoModuleData *>(md);
		if (!src.csiThingTemplate.empty())
			d->m_thingTemplate = src.csiThingTemplate.c_str();
		d->m_count = src.csiCount;
		d->m_buildableDistance = SageBinaryBinder::iniQuantizeNum(src.csiBuildableDistance);
		d->m_hasConnectionShadow = src.csiHasConnectionShadow ? TRUE : FALSE;
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_REBUILD_HOLE:
	{
		CC3RebuildHoleBehaviorModuleData *d = static_cast<CC3RebuildHoleBehaviorModuleData *>(md);
		if (!src.rhWorkerTemplate.empty())
			d->m_workerTemplateName = src.rhWorkerTemplate.c_str();
		d->m_workerRespawnDelaySeconds = SageBinaryBinder::iniQuantizeNum(src.rhWorkerRespawnDelaySec);
		if (src.rhHasHealthRegenPct)
			d->m_holeHealthRegenPercentPerSecond = SageBinaryBinder::iniQuantizeNum(src.rhHealthRegenPct) / 100.0f;
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_FLAMMABLE_UPDATE:
	{
		CC3FlammableUpdateModuleData *d = static_cast<CC3FlammableUpdateModuleData *>(md);
		d->m_burnedDelaySeconds = SageBinaryBinder::iniQuantizeNum(src.flamBurnedDelaySec);
		d->m_aflameDurationSeconds = SageBinaryBinder::iniQuantizeNum(src.flamAflameDurationSec);
		d->m_aflameDamageAmount = src.flamAflameDamageAmount;
		d->m_aflameDamageDelaySeconds = SageBinaryBinder::iniQuantizeNum(src.flamAflameDamageDelaySec);
		if (!src.flamBurningSound.empty())
			d->m_burningSoundName = src.flamBurningSound.c_str();
		d->m_flameDamageLimit = SageBinaryBinder::iniQuantizeNum(src.flamDamageLimit);
		d->m_flameDamageExpirationSeconds = SageBinaryBinder::iniQuantizeNum(src.flamDamageExpirationSec);
		d->m_runToWaterDepth = SageBinaryBinder::iniQuantizeNum(src.flamRunToWaterDepth);
		d->m_runToWaterSearchRadius = SageBinaryBinder::iniQuantizeNum(src.flamRunToWaterRadius);
		d->m_runToWaterSearchIncrement = SageBinaryBinder::iniQuantizeNum(src.flamRunToWaterIncrement);
		d->m_anyDamageType = src.flamAnyDamageType ? TRUE : FALSE;
		if (!src.flamDamageType.empty())
		{
			const Int dtBit = DamageTypeFlags::getSingleBitFromName(src.flamDamageType.c_str());
			if (dtBit >= 0)
				d->m_damageType = (DamageType)dtBit;
		}
		if (!src.flamFireFXBone.empty())
			d->m_fireFXBone = src.flamFireFXBone.c_str();
		if (!src.flamFireFX.empty() && TheSageFXListStore)
			d->m_fireFX = TheSageFXListStore->findFXList(src.flamFireFX.c_str());
		bindRA3CustomAnim(src.flamCustomAnim, src.flamCustomAnimFrames, d->m_customAnim);
		d->m_setBurnedStatus = src.flamSetBurnedStatus ? TRUE : FALSE;
		d->m_swapModelWhenAflame = src.flamSwapModelAflame ? TRUE : FALSE;
		d->m_swapModelWhenQuenched = src.flamSwapModelQuenched ? TRUE : FALSE;
		d->m_swapTextureWhenAflame = src.flamSwapTexAflame ? TRUE : FALSE;
		d->m_swapTextureWhenQuenched = src.flamSwapTexQuenched ? TRUE : FALSE;
		d->m_burnContained = src.flamBurnContained ? TRUE : FALSE;
		d->m_runToWater = src.flamRunToWater ? TRUE : FALSE;
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_AI_SPECIAL_POWER_UPDATE:
	{
		CC3AISpecialPowerUpdateModuleData *d = static_cast<CC3AISpecialPowerUpdateModuleData *>(md);
		if (!src.aispCommandButton.empty())
			d->m_commandButtonName = src.aispCommandButton.c_str();
		if (!src.aispSecondaryCommandButton.empty())
			d->m_secondaryCommandButtonName = src.aispSecondaryCommandButton.c_str();
		d->m_specialPowerAIType = src.aispType;
		d->m_specialPowerRadius = SageBinaryBinder::iniQuantizeNum(src.aispRadius);
		d->m_reinforceDistance = SageBinaryBinder::iniQuantizeNum(src.aispReinforceDistance);
		if (!src.aispSpellMakesStructure.empty())
			d->m_spellMakesAStructure = src.aispSpellMakesStructure.c_str();
		if (!src.aispSpecificUnit.empty())
			d->m_specificUnit = src.aispSpecificUnit.c_str();
		assignAsciiVec(src.aispUnitKindOf, d->m_unitKindOf);
		assignAsciiVec(src.aispAllyInclude, d->m_allyUnitInclude);
		assignAsciiVec(src.aispAllyExclude, d->m_allyUnitExclude);
		assignAsciiVec(src.aispEnemyInclude, d->m_enemyUnitInclude);
		assignAsciiVec(src.aispEnemyExclude, d->m_enemyUnitExclude);
		d->m_minimumCutoff = src.aispMinimumCutoff;
		d->m_updateTimeSeconds = SageBinaryBinder::iniQuantizeNum(src.aispUpdateTimeSec);
		d->m_maxFrequency = src.aispMaxFrequency;
		d->m_randomizeTargetLocation = src.aispRandomizeTarget ? TRUE : FALSE;
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_WALL_HUB:
	{
		RA3WallHubBehaviorModuleData *d = static_cast<RA3WallHubBehaviorModuleData *>(md);
		if (!src.whHubCap.empty()) d->m_hubCapTemplateId = src.whHubCap.c_str();
		if (!src.whDefaultSeg.empty()) d->m_defaultSegmentTemplateId = src.whDefaultSeg.c_str();
		if (!src.whCliffCap.empty()) d->m_cliffCapTemplateId = src.whCliffCap.c_str();
		if (!src.whShoreCap.empty()) d->m_shoreCapTemplateId = src.whShoreCap.c_str();
		if (!src.whBorderCap.empty()) d->m_borderCapTemplateId = src.whBorderCap.c_str();
		if (!src.whElevatedSeg.empty()) d->m_elevatedSegmentTemplateId = src.whElevatedSeg.c_str();
		d->m_builderRadius = SageBinaryBinder::iniQuantizeNum(src.whBuilderRadius);
		d->m_maxBuildoutDistance = SageBinaryBinder::iniQuantizeNum(src.whMaxBuildoutDist);
		d->m_options = src.whOptions;
		d->m_staggeredBuildFactor = src.whStaggeredFactor;
		assignAsciiVec(src.whSegmentPattern, d->m_segmentPattern);
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_COMBINED_INFO:
	{
		RA3CombinedInfoModuleData *d = static_cast<RA3CombinedInfoModuleData *>(md);
		if (!src.ciDockingBone.empty())
			d->m_dockingBone = src.ciDockingBone.c_str();
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_DAMAGE_STATE_LIST:
	{
		RA3DamageStateListModuleData *d = static_cast<RA3DamageStateListModuleData *>(md);
		for (const auto &es : src.dslEntries)
		{
			RA3DamageStateListModuleData::Entry e;
			e.minHealth = SageBinaryBinder::iniQuantizeNum(es.minHealth);
			e.maxHealth = SageBinaryBinder::iniQuantizeNum(es.maxHealth);
			assignAsciiVec(es.statuses, e.objectStatuses);
			for (const std::string &mcName : es.modelConds)
			{
				const Int bit = ModelConditionFlags::getSingleBitFromName(mcName.c_str());
				if (bit >= 0)
					e.modelConditions.set((ModelConditionFlagType)bit);
			}
			d->m_entries.push_back(std::move(e));
		}
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_POWER_UPDATE:
	{
		RA3PowerUpdateModuleData *d = static_cast<RA3PowerUpdateModuleData *>(md);
		d->m_updatePeriodSeconds = SageBinaryBinder::iniQuantizeNum(src.puUpdatePeriodSec);
		d->m_reloadTimeSeconds = SageBinaryBinder::iniQuantizeNum(src.puReloadTimeSec);
		d->m_durationSeconds = SageBinaryBinder::iniQuantizeNum(src.puDurationSec);
		d->m_type = src.puType;
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_TIBERIUM_GROWTH_MOD:
	{
		RA3TiberiumGrowthModBehaviorModuleData *d = static_cast<RA3TiberiumGrowthModBehaviorModuleData *>(md);
		d->m_greenTiberiumMultiplier = SageBinaryBinder::iniQuantizeNum(src.tgmGreenMult);
		d->m_blueTiberiumMultiplier = SageBinaryBinder::iniQuantizeNum(src.tgmBlueMult);
		if (src.tgmHasDieMux)
			bindRA3DieMuxData(src.tgmDieMux, d->m_dieMuxData);
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_CLUSTER_BOMB:
	{
		RA3ClusterBombUpdateModuleData *d = static_cast<RA3ClusterBombUpdateModuleData *>(md);
		if (!src.cbWeapon.empty() && TheWeaponStore)
			d->m_weapon = TheWeaponStore->findWeaponTemplate(AsciiString(src.cbWeapon.c_str()));
		if (!src.cbInitialWeapon.empty() && TheWeaponStore)
			d->m_initialWeapon = TheWeaponStore->findWeaponTemplate(AsciiString(src.cbInitialWeapon.c_str()));
		d->m_radius = SageBinaryBinder::iniQuantizeNum(src.cbRadius);
		d->m_numBomblets = src.cbNumBomblets;
		d->m_minDelaySeconds = SageBinaryBinder::iniQuantizeNum(src.cbMinDelaySec);
		d->m_maxDelaySeconds = SageBinaryBinder::iniQuantizeNum(src.cbMaxDelaySec);
		if (!src.cbBombletFX.empty() && TheSageFXListStore)
			d->m_bombletFX = TheSageFXListStore->findFXList(src.cbBombletFX.c_str());
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_RANDOM_MODEL_COND:
	{
		RA3RandomModelConditionModuleData *d = static_cast<RA3RandomModelConditionModuleData *>(md);
		for (const auto &toks : src.rmcConditionSets)
		{
			ModelConditionFlags flags;
			flags.clear();
			for (const std::string &tk : toks)
			{
				if (_stricmp(tk.c_str(), "NONE") == 0)
					continue;
				const Int bit = ModelConditionFlags::getSingleBitFromName(tk.c_str());
				if (bit >= 0)
					flags.set((ModelConditionFlagType)bit);
			}
			d->m_conditionSets.push_back(flags);
		}
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_STORE_PURCHASED_UPGRADE:
	{
		RA3StorePurchasedUpgradeBehaviorModuleData *d = static_cast<RA3StorePurchasedUpgradeBehaviorModuleData *>(md);
		d->m_maxPlayerUpgrades = src.spuMaxPlayerUpgrades;
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_AREA_RESTRICT_POWER:
	{
		RA3AreaRestrictSpecialPowerBehaviorModuleData *d = static_cast<RA3AreaRestrictSpecialPowerBehaviorModuleData *>(md);
		d->m_restrictionType = src.rspRestrictionType;
		if (!src.rspAreaName.empty())
			d->m_areaName = src.rspAreaName.c_str();
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_RESTRICT_POWER:
	{
		RA3RestrictSpecialPowerBehaviorModuleData *d = static_cast<RA3RestrictSpecialPowerBehaviorModuleData *>(md);
		d->m_restrictionType = src.rspRestrictionType;
		if (!src.rspDependentObject.empty())
			d->m_dependentObjectName = src.rspDependentObject.c_str();
		for (float r : src.rspDependentRadii)
			d->m_dependentObjectRadii.push_back(SageBinaryBinder::iniQuantizeNum(r));
		d->m_considerSpecialPowerRadius = src.rspConsiderSpecialPowerRadius ? TRUE : FALSE;
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_BEAM_TARGET:
		break;
	case Sage::BinaryCC3ModuleSpec::CC3_LARGE_GROUP_AUDIO:
	{
		CC3LargeGroupAudioUpdateModuleData *d = static_cast<CC3LargeGroupAudioUpdateModuleData *>(md);
		d->m_framesBetweenUpdatesMin = src.lgaFramesMin;
		d->m_framesBetweenUpdatesVariation = src.lgaFramesVar;
		d->m_unitWeight = src.lgaUnitWeight;
		for (uint32_t k : src.lgaKeys)
			d->m_largeGroupKeys.push_back(k);
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_TIBERIUM_FIELD_BEHAVIOR:
	{
		RA3TiberiumFieldBehaviorModuleData *d = static_cast<RA3TiberiumFieldBehaviorModuleData *>(md);
		if (!src.tfbThingToSpawn.empty())
			d->m_thingToSpawn = src.tfbThingToSpawn.c_str();
		d->m_radius = SageBinaryBinder::iniQuantizeNum(src.radius);
		d->m_fieldResolution = (Int)src.fieldResolution;
		d->m_maxFieldMoney = src.maxFieldMoney;
		d->m_startingFieldMoney = src.startingFieldMoney;
		d->m_spawnOffset = SageBinaryBinder::iniQuantizeNum(src.spawnOffset);
		d->m_clusterScaleFactor = SageBinaryBinder::iniQuantizeNum(src.tfbClusterScaleFactor);
		d->m_clusterPowerFactor = SageBinaryBinder::iniQuantizeNum(src.tfbClusterPowerFactor);
		d->m_crystalGrowthRate = src.crystalGrowthRate;
		d->m_lifetimeFieldMoney = src.tfbLifetimeFieldMoney;
		d->m_killWhenEmpty = src.killWhenEmpty ? TRUE : FALSE;
		d->m_allowStartingGrow = src.allowStartingGrow ? TRUE : FALSE;
		d->m_damageUpdateFrequencySeconds = SageBinaryBinder::iniQuantizeNum(src.tfbDamageUpdateFreqSec);
		d->m_healUpdateFrequencySeconds = SageBinaryBinder::iniQuantizeNum(src.tfbHealUpdateFreqSec);
		d->m_damageRadiusAdd = SageBinaryBinder::iniQuantizeNum(src.tfbDamageRadiusAdd);
		d->m_healRadiusAdd = SageBinaryBinder::iniQuantizeNum(src.tfbHealRadiusAdd);
		if (!src.tfbDamageFilter.empty())
		{
			d->m_damageFilter.parseString(src.tfbDamageFilter.c_str());
			d->m_damageFilter.setGameKindsAlways();
		}
		if (!src.tfbHealFilter.empty())
		{
			d->m_healFilter.parseString(src.tfbHealFilter.c_str());
			d->m_healFilter.setGameKindsAlways();
		}
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_TIBERIUM_CRYSTAL_BEHAVIOR:
	{
		RA3TiberiumCrystalBehaviorModuleData *d = static_cast<RA3TiberiumCrystalBehaviorModuleData *>(md);
		d->m_numBoxes = src.tcbNumBoxes;
		d->m_valuePerBox = src.tcbValuePerBox;
		d->m_growthStages = src.tcbGrowthStages;
		d->m_timeBetweenGrowthStages = SageBinaryBinder::iniQuantizeNum(src.tcbTimeBetweenStages);
		d->m_growthTimePerStage = SageBinaryBinder::iniQuantizeNum(src.tcbGrowthTimePerStage);
		if (src.tcbHasRadarColor)
		{
			d->m_hasRadarColor = TRUE;
			d->m_radarColor.red = src.tcbRadarR;
			d->m_radarColor.green = src.tcbRadarG;
			d->m_radarColor.blue = src.tcbRadarB;
			d->m_radarColor.alpha = src.tcbRadarA;
		}
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_TEMP_DEFECT:
	{
		RA3TemporarilyDefectUpdateModuleData *d = static_cast<RA3TemporarilyDefectUpdateModuleData *>(md);
		d->m_defectionFrameCount = src.defectionFrameCount;
		break;
	}
	case Sage::BinaryCC3ModuleSpec::CC3_SALVAGER_INFO:
	{
		CC3SalvagerInfoModuleData *d = static_cast<CC3SalvagerInfoModuleData *>(md);
		d->m_salvageRadius = SageBinaryBinder::iniQuantizeNum(src.salvageRadius);
		d->m_percentageOfBountyRecycled = SageBinaryBinder::iniQuantizeNum(src.percentageOfBountyRecycled);
		d->m_useBountyNotUnitCost = src.useBountyNotUnitCost ? TRUE : FALSE;
		break;
	}
	case Sage::BinaryCC3ModuleSpec::KW_TIBERIUM_FIELD_MOD:
	{
		CC3TiberiumFieldModBehaviorModuleData *d = static_cast<CC3TiberiumFieldModBehaviorModuleData *>(md);
		if (src.hasDieMux)
		{
			bindZHDieMuxData(src.dieMux, d->m_dieMuxData);
			assignAsciiVec(src.dieMux.ra3ExemptStatus, d->m_ra3ExemptStatus);
			assignAsciiVec(src.dieMux.ra3RequiredStatus, d->m_ra3RequiredStatus);
		}
		assignAsciiVec(src.tibFieldModStatus, d->m_objectStatus);
		if (!src.tibFieldModModelCondition.empty())
			bindModelConditions(src.tibFieldModModelCondition, d->m_modelCondition);
		break;
	}
	case Sage::BinaryCC3ModuleSpec::KW_FLOOD_UPDATE:
	{
		CC3FloodUpdateModuleData *d = static_cast<CC3FloodUpdateModuleData *>(md);
		d->m_angleOfFlow = SageBinaryBinder::iniQuantizeNum(src.angleOfFlow);
		d->m_isDirectionRelative = src.isDirectionRelative ? TRUE : FALSE;
		for (const auto &fm : src.floodMembers)
		{
			CC3FloodMemberData item;
			item.m_unitType = fm.unitType.c_str();
			item.m_speed = SageBinaryBinder::iniQuantizeNum(fm.speed);
			Coord3D *pts[4] = {
				&item.m_controlPointOffsetOne,
				&item.m_controlPointOffsetTwo,
				&item.m_controlPointOffsetThree,
				&item.m_controlPointOffsetFour
			};
			for (int i = 0; i < 4; ++i)
			{
				pts[i]->x = SageBinaryBinder::iniQuantizeNum(fm.cp[i][0]);
				pts[i]->y = SageBinaryBinder::iniQuantizeNum(fm.cp[i][1]);
				pts[i]->z = SageBinaryBinder::iniQuantizeNum(fm.cp[i][2]);
			}
			d->m_dataList.push_back(std::move(item));
		}
		break;
	}
	default:
		break;
	}
}

void attachModuleToTemplate(ThingTemplate *tt, ModuleInfo *mi,
	ModuleInfo &behaviorMi, ModuleInfo &drawMi, ModuleInfo &clientUpdateMi,
	Bool isBody, ModuleType type,
	const AsciiString &className, const AsciiString &moduleTag, ModuleData *data)
{
	if (!tt || !mi || !data)
		return;
	const Int interfaceMask = TheModuleFactory->findModuleInterfaceMask(className, type);
	if (isBody)
	{
		if ((interfaceMask & MODULEINTERFACE_BODY) == 0)
			throw INI_INVALID_DATA;
	}
	else
	{
		if ((interfaceMask & MODULEINTERFACE_BODY) != 0)
			throw INI_INVALID_DATA;
	}
	behaviorMi.clearCopiedFromDefaultEntries(interfaceMask, className, tt);
	drawMi.clearCopiedFromDefaultEntries(interfaceMask, className, tt);
	clientUpdateMi.clearCopiedFromDefaultEntries(interfaceMask, className, tt);
	if (data->isAiModuleData() && !data->isAdditionalAiModuleData())
		mi->clearAiModuleInfo();
	mi->addModuleInfo(tt, className, moduleTag, data, interfaceMask, FALSE, FALSE);
}

void bindLocomotorSetsToTemplate(ThingTemplate *tt, const std::vector<Sage::BinaryLocomotorSetSpec> &sets)
{
	if (!tt || sets.empty())
		return;
	AIUpdateModuleData *aiData = tt->friend_getAIModuleInfo();
	if (!aiData)
		throw INI_INVALID_DATA;
	AIUpdateModuleData *otherAI = tt->friend_getAdditionalAIModuleInfo();
	for (const Sage::BinaryLocomotorSetSpec &ls : sets)
	{
		const int setIdx = indexInList(ls.setName.c_str(), kBinderLocomotorSetNames);
		if (setIdx < 0 || setIdx >= LOCOMOTORSET_COUNT)
			throw INI_INVALID_DATA;
		const LocomotorSetType setType = (LocomotorSetType)setIdx;
		aiData->m_locomotorTemplates[setType].clear();
		for (const std::string &locoName : ls.locomotorNames)
		{
			if (locoName.empty() || _stricmp(locoName.c_str(), "None") == 0)
				continue;
			const NameKeyType locoKey = NAMEKEY(locoName.c_str());
			const LocomotorTemplate *lt = TheLocomotorStore ? TheLocomotorStore->findLocomotorTemplate(locoKey) : nullptr;
			if (!lt)
				throw INI_INVALID_DATA;
			aiData->m_locomotorTemplates[setType].push_back(lt);
		}
		if (otherAI && otherAI != aiData)
			otherAI->m_locomotorTemplates[setType] = aiData->m_locomotorTemplates[setType];
	}
}

void bindRA3LocomotorSetsToTemplate(ThingTemplate *tt, const std::vector<Sage::BinaryRA3LocomotorSetSpec> &sets)
{
	if (!tt || sets.empty())
		return;
	AIUpdateModuleData *baseAI = tt->friend_getAIModuleInfo();
	if (!baseAI)
		throw INI_INVALID_DATA;
	RA3AIUpdateModuleData *aiData = static_cast<RA3AIUpdateModuleData *>(baseAI);
	RA3AIUpdateModuleData *otherAI = static_cast<RA3AIUpdateModuleData *>(tt->friend_getAdditionalAIModuleInfo());
	for (const Sage::BinaryRA3LocomotorSetSpec &ls : sets)
	{
		const int setIdx = indexInList(ls.setName.c_str(), kBinderLocomotorSetNames);
		if (setIdx < 0 || setIdx >= LOCOMOTORSET_COUNT)
			throw INI_INVALID_DATA;
		const LocomotorSetType setType = (LocomotorSetType)setIdx;
		aiData->m_ra3LocomotorSets[setType].clear();
		for (const Sage::BinaryRA3LocomotorSetEntrySpec &entry : ls.entries)
		{
			if (entry.locomotorName.empty() || _stricmp(entry.locomotorName.c_str(), "None") == 0)
				continue;
			const NameKeyType locoKey = NAMEKEY(entry.locomotorName.c_str());
			const RA3LocomotorTemplate *lt = TheRA3LocomotorTemplateStore
				? TheRA3LocomotorTemplateStore->findLocomotorTemplate(locoKey)
				: nullptr;
			if (!lt)
				throw INI_INVALID_DATA;
			aiData->m_ra3LocomotorSets[setType].push_back({lt, entry.speed, entry.gravityMult});
		}
		if (otherAI && otherAI != aiData)
			otherAI->m_ra3LocomotorSets[setType] = aiData->m_ra3LocomotorSets[setType];
	}
}

} // namespace

void SageBinaryBinder::bindProjectiles(const Sage::ImportResult &r)
{
	bindObjectList(r.binaryProjectiles);
}

void SageBinaryBinder::bindCreatedObjects(const Sage::ImportResult &r)
{
	bindObjectList(r.binaryCreatedObjects);
}

void SageBinaryBinder::bindObjects(const Sage::ImportResult &r)
{
	bindObjectList(r.binaryObjects);
}

void SageBinaryBinder::bindObjectList(const std::vector<Sage::BinaryObjectItem> &items)
{
	if (!TheThingFactory || !TheModuleFactory || !TheRA3GameObjectStore || items.empty())
		return;
	setFPMode();

	for (const Sage::BinaryObjectItem &item : items)
	{
		const AsciiString name(item.name.c_str());
		ThingTemplate *tt = nullptr;
		const ThingTemplate *before = TheThingFactory->findTemplate(name, FALSE);
		// (what an object makes comes with it: another import brought this one already; its modules once, as the original's data has them)
		static const char *const twice = GGC_LOGIC_ENV("GGC_RA3_IMPORT_TWICE_OLD");
		if (before && (before->getBehaviorModuleInfo().getCount() > 0 || before->getDrawModuleInfo().getCount() > 0) && !(twice && twice[0] == '1'))
			continue;
		RA3GameObjectTemplate *made = TheRA3GameObjectStore->createOrFind(name, tt);
		if (!made)
			continue;
		RA3GameObjectTemplate &gameObject = *made;

		if (!item.displayNameLabel.empty() && TheGameText != nullptr)
		{
			UnicodeString translated = TheGameText->fetch(item.displayNameLabel.c_str());
			if (translated.isEmpty())
				throw INI_INVALID_DATA;
			tt->m_displayName.set(translated.str());
		}

		// 1. Draw modules
		for (const Sage::BinaryDrawModuleSpec &ds : item.draws)
		{
			const AsciiString cls(CC3Modules::engineClass(ds.className.c_str()));
			const AsciiString tag(ds.moduleTag.c_str());
			ModuleData *md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_DRAW, tag);
			if (!md)
				throw INI_INVALID_DATA;
			Int slotIds[12] = {};
			Int slotOrders[12] = {};
			Int slotCount = 0;
			for (size_t i = 0; i < ds.weaponSlots.size() && i < 12; ++i)
			{
				slotIds[slotCount] = ds.weaponSlots[i].first;
				slotOrders[slotCount] = ds.weaponSlots[i].second;
				++slotCount;
			}
			md->initFromSageDraw(AsciiString(ds.gameObjectTag.c_str()), ds.drawModuleIndex,
				AsciiString(ds.model.c_str()), AsciiString(ds.turretBone.c_str()), AsciiString(ds.turretPitchBone.c_str()),
				slotIds, slotOrders, slotCount);
			attachModuleToTemplate(tt, &tt->m_drawModuleInfo,
				tt->m_behaviorModuleInfo, tt->m_drawModuleInfo, tt->m_clientUpdateModuleInfo,
				FALSE, MODULETYPE_DRAW, cls, tag, md);
		}

		// 2. Audio fields & UnitSpecificSounds
		for (const auto &af : item.audioFields)
		{
			const Int audioIdx = mapTTAudioFieldIndex(af.first);
			if (audioIdx < 0 || audioIdx >= TTAUDIO_COUNT)
				continue;
			RefCountPtr<DynamicAudioEventRTS> &slot = tt->m_audioarray.m_audio[audioIdx];
			if (_stricmp(af.second.c_str(), "NoSound") == 0)
			{
				slot.Clear();
			}
			else
			{
				if (slot == nullptr)
					slot = Create_No_Add_Ref(newInstance(DynamicAudioEventRTS));
				slot->setEventName(AsciiString(af.second.c_str()));
			}
			if (slot != nullptr && TheAudio != nullptr)
				TheAudio->getInfoForAudioEvent(slot.Peek());
		}
		if (!item.perUnitSounds.empty())
		{
			tt->m_perUnitSounds.clear();
			for (const auto &ns : item.perUnitSounds)
			{
				AudioEventRTS ev;
				if (!ns.second.empty())
					ev.setEventName(AsciiString(ns.second.c_str()));
				tt->m_perUnitSounds.insert(std::make_pair(AsciiString(ns.first.c_str()), ev));
			}
		}

		// 3. KindOf, RA3KindOf, RA3KindOfExtra, EditorSorting
		if (!item.kindOfNames.empty())
		{
			tt->m_kindof.clear();
			for (const std::string &kn : item.kindOfNames)
			{
				const Int bit = KindOfMaskType::getSingleBitFromName(kn.c_str());
				if (bit >= 0)
					tt->m_kindof.set((KindOfType)bit);
			}
#if RTS_GENERALS
			if (tt->m_kindof.test(KINDOF_AIRFIELD))
				tt->m_kindof.set(KINDOF_FS_AIRFIELD);
			if (tt->m_kindof.test(KINDOF_DRONE))
				tt->m_kindof.set(KINDOF_NO_SELECT);
#endif
		}
		if (!item.ra3KindOfNames.empty())
		{
			std::vector<AsciiString> names;
			assignAsciiVec(item.ra3KindOfNames, names);
			gameObject.setKindOf(names);
		}
		if (!item.editorSorting.empty())
		{
			if (item.editorSorting == "STRUCTURE") tt->m_editorSorting = (Byte)ES_STRUCTURE;
			else if (item.editorSorting == "INFANTRY") tt->m_editorSorting = (Byte)ES_INFANTRY;
			else if (item.editorSorting == "VEHICLE") tt->m_editorSorting = (Byte)ES_VEHICLE;
			else if (item.editorSorting == "SHRUBBERY") tt->m_editorSorting = (Byte)ES_SHRUBBERY;
			else if (item.editorSorting == "SYSTEM") tt->m_editorSorting = (Byte)ES_SYSTEM;
			else tt->m_editorSorting = (Byte)ES_MISC_MAN_MADE;
		}

		// 4. Crushing
		if (item.hasCrushLevels)
		{
			gameObject.m_crusherInfo.m_crusherLevel = (UnsignedByte)std::max(0, std::min(255, item.crusherLevel));
			gameObject.m_crusherInfo.m_crushableLevel = (UnsignedByte)std::max(0, std::min(255, item.crushableLevel));
		}
		if (item.ra3CrushAllies)
			gameObject.m_crusherInfo.m_crushAllies = TRUE;
		if (!item.ra3CrushWeapon.empty() && TheWeaponStore != nullptr)
			gameObject.m_crusherInfo.m_crushWeapon = TheWeaponStore->findWeaponTemplate(AsciiString(item.ra3CrushWeapon.c_str()));
		if (item.ra3CrushWhileStationary)
			gameObject.m_crusherInfo.m_crushWhileStationary = TRUE;
		if (item.hasRA3MinCrushVelocity)
			gameObject.m_crusherInfo.m_minCrushVelocity = iniQuantizeNum(item.ra3MinCrushVelocity);
		if (item.hasRA3CrushKillDelay)
			gameObject.m_crusherInfo.m_killDelayMs = item.ra3CrushKillDelayMs;
		if (item.hasRA3CrushDirectionCheck)
			gameObject.m_crusherInfo.m_useDirectionCheck = item.ra3CrushDirectionCheck ? TRUE : FALSE;
		if (item.hasRA3VehicleStyleCrush)
			gameObject.m_crusherInfo.m_vehicleStyleCrush = item.ra3VehicleStyleCrush ? TRUE : FALSE;
		if (item.ra3AllowAllyCrush)
			gameObject.m_crusherInfo.m_allowAllyCrush = TRUE;
		if (item.ra3CannotCrushTarget)
			gameObject.m_crusherInfo.m_cannotCrushTarget = TRUE;
		if (item.ra3CrushAircraftWhileStationary)
			gameObject.m_crusherInfo.m_crushAircraftWhileStationary = TRUE;
		if (item.ra3ShouldSquishOnCollide)
			gameObject.m_crusherInfo.m_shouldSquishOnCollide = TRUE;
		if (item.ra3DecelerateForAllCollides)
			gameObject.m_crusherInfo.m_decelerateForAllCollides = TRUE;
		for (const Sage::BinaryExtraCrushDelaySpec &ed : item.ra3ExtraCrushDelays)
		{
			RA3CrusherInfo::ExtraKillDelay entry;
			entry.delayMs = ed.delayMs;
			entry.deceleratePct = iniQuantizeNum(ed.deceleratePct);
			entry.filter = ed.filter.c_str();
			gameObject.m_crusherInfo.m_extraKillDelays.push_back(entry);
		}
		for (const Sage::BinaryExtraCrushSpec &ec : item.ra3ExtraCrush)
		{
			RA3CrusherInfo::ExtraLevels entry;
			entry.crusher = (UnsignedByte)std::max(0, std::min(255, ec.crusher));
			entry.crushable = (UnsignedByte)std::max(0, std::min(255, ec.crushable));
			for (const std::string &cn : ec.conditions)
			{
				const Int bit = ModelConditionFlags::getSingleBitFromName(cn.c_str());
				if (bit >= 0)
					entry.conditions.push_back(bit);
			}
			if (!ec.filter.empty())
				entry.filter = ec.filter.c_str();
			if (!entry.conditions.empty() || entry.filter.isNotEmpty())
				gameObject.m_crusherInfo.m_extraLevels.push_back(entry);
		}

		// 5. Production, economy, UI, veterancy
		if (item.hasBuildTime)
			gameObject.m_resourceInfo.m_buildTime = iniQuantizeNum(item.buildTime);
		if (item.hasBuildCost)
			gameObject.m_resourceInfo.m_buildCost = std::max(0, std::min(65535, item.buildCost));
		if (!item.commandSet.empty())
			tt->m_commandSetString = item.commandSet.c_str();
		if (item.ra3MaxSimultaneousOfType != 0)
			gameObject.m_maxSimultaneousOfType = item.ra3MaxSimultaneousOfType;
		if (item.ra3RefundValue != 0)
			gameObject.m_resourceInfo.m_refundValue = item.ra3RefundValue;
		if (item.ra3JustBuiltTime > 0.0f)
			gameObject.m_justBuiltTime = iniQuantizeNum(item.ra3JustBuiltTime);
		if (item.kwCaptureTime > 0.0f)
			gameObject.m_captureTime = iniQuantizeNum(item.kwCaptureTime);
		if (item.ra3HasObjectStatuses)
		{
			gameObject.m_hasObjectStatuses = TRUE;
			assignAsciiVec(item.ra3WeaponStatusSlots, gameObject.m_weaponStatusSlots);
			assignAsciiVec(item.ra3InitialStatuses, gameObject.m_initialStatuses);
			assignAsciiVec(item.ra3Rules4Statuses, gameObject.m_rules4Statuses);
		}
		if (!item.ra3EquivalentTo.empty())
			assignAsciiVec(item.ra3EquivalentTo, gameObject.m_equivalentTo);
		if (item.hasPlacementViewAngle)
			tt->m_placementViewAngle = degToRad(item.placementViewAngleDeg);
		if (!item.ra3QueueType.empty())
			gameObject.m_queueType = item.ra3QueueType.c_str();
		if (!item.ra3ButtonImage.empty())
			gameObject.m_buttonImage = item.ra3ButtonImage.c_str();
		if (!item.ra3Portrait.empty())
			gameObject.m_portrait = item.ra3Portrait.c_str();
		if (item.hasRA3SubGroupPriority)
			gameObject.m_subGroupPriority = item.ra3SubGroupPriority;
		if (item.hasRA3PathPriority)
			gameObject.m_pathPriority = item.ra3PathPriority;
		if (item.ra3UnitCategory >= 0)
			gameObject.m_unitCategory = item.ra3UnitCategory;
		if (item.ra3WeaponCategory >= 0)
			gameObject.m_weaponCategory = item.ra3WeaponCategory;
		if (item.hasScale)
			tt->m_assetScale = iniQuantizeNum(item.scale);
		if (item.hasInstanceScaleFuzziness)
			tt->m_instanceScaleFuzziness = iniQuantizeNum(item.instanceScaleFuzziness);
		if (!item.ra3UnitIntroVideo.empty())
			gameObject.m_unitIntroVideo = item.ra3UnitIntroVideo.c_str();
		if (!item.ra3UnitIntroAudio.empty())
			gameObject.m_unitIntroAudio = item.ra3UnitIntroAudio.c_str();
		if (!item.radarPriority.empty())
		{
			if (item.radarPriority == "NOT_ON_RADAR") tt->m_radarPriority = (Byte)RADAR_PRIORITY_NOT_ON_RADAR;
			else if (item.radarPriority == "STRUCTURE") tt->m_radarPriority = (Byte)RADAR_PRIORITY_STRUCTURE;
			else if (item.radarPriority == "UNIT") tt->m_radarPriority = (Byte)RADAR_PRIORITY_UNIT;
		}
		if (item.hasTransportSlotCount)
			gameObject.m_transportSlotCount = (UnsignedByte)std::max(0, std::min(255, item.transportSlotCount));
		if (item.hasVeterancy)
		{
			for (Int i = 0; i < LEVEL_COUNT && i < 4; ++i)
			{
				tt->m_experienceValues[i] = item.experienceValue[i];
				tt->m_experienceRequired[i] = item.experienceRequired[i];
			}
			gameObject.m_isTrainable = item.isTrainable ? TRUE : FALSE;
		}

		// 6. Prerequisites, Energy, Vision
		{
			const Sage::Game objGame = SageAssetManager::gameForEngineName(item.name.c_str());
			if (TheNameKeyGenerator)
			{
				const NameKeyType objKey = TheNameKeyGenerator->nameToKey(tt->getName());
				RA3GameDependency::clearForTemplate(objKey);
				RA3GameDependency dep;
				bool hasDirectDep = false;
				SageAssetManager *mgr = SageAssetManager::forGame(objGame);
				const std::string rawObjName = Sage::dataObjectName(item.name.c_str());
				const Sage::Asset *objAsset = mgr ? mgr->find("GameObject", rawObjName.c_str()) : nullptr;
				if (!objAsset && SageAssetManager::mapManager())
					objAsset = SageAssetManager::mapManager()->find("GameObject", rawObjName.c_str());
				if (objAsset && objAsset->data)
				{
					SageAssetManager *depMgr = (SageAssetManager::mapManager() && SageAssetManager::mapManager()->find("GameObject", rawObjName.c_str()) == objAsset)
						? SageAssetManager::mapManager()
						: mgr;
					const Sage::TokenObject root = Sage::TokenObject::root(*objAsset);
					const Sage::TokenObject depTok = root.object("GameDependency");
					if (depTok.valid())
					{
						dep.initFromTokenObject(depTok, objGame, [depMgr, mgr](const char *type, uint32_t id) -> const Sage::Asset * {
							const Sage::Asset *found = depMgr ? depMgr->find(Sage::hash(type), id) : nullptr;
							return found ? found : (mgr ? mgr->find(Sage::hash(type), id) : nullptr);
						});
						hasDirectDep = true;
					}
				}
				if (!hasDirectDep && !item.prerequisites.empty())
				{
					for (const Sage::BinaryPrerequisiteSpec &ps : item.prerequisites)
					{
						switch (ps.kind)
						{
						case Sage::BinaryPrerequisiteSpec::PREREQ_OBJECT:
							for (const std::string &nm : ps.names)
								dep.addRequiredObject(AsciiString(nm.c_str()));
							break;
						case Sage::BinaryPrerequisiteSpec::PREREQ_ANY_OBJECT:
							if (!ps.depObjectFilter.empty())
								dep.setObjectFilterFromString(ps.depObjectFilter.c_str());
							break;
						case Sage::BinaryPrerequisiteSpec::PREREQ_DEP_FILTER_ONLY:
							if (!ps.depObjectFilter.empty())
								dep.setObjectFilterFromString(ps.depObjectFilter.c_str());
							break;
						case Sage::BinaryPrerequisiteSpec::PREREQ_UPGRADE:
							if (!ps.names.empty())
								dep.addNeededUpgrade(AsciiString(ps.names[0].c_str()));
							break;
						case Sage::BinaryPrerequisiteSpec::PREREQ_FORBIDDEN_UPGRADE:
							if (!ps.names.empty())
								dep.addForbiddenUpgrade(AsciiString(ps.names[0].c_str()));
							break;
						case Sage::BinaryPrerequisiteSpec::PREREQ_DEP_FORBIDDEN_CONDITIONS:
							for (const std::string &nm : ps.names)
								dep.addForbiddenModelConditionName(nm.c_str());
							break;
						case Sage::BinaryPrerequisiteSpec::PREREQ_DEP_REQUIRED_CONDITIONS_ANY:
							for (const std::string &nm : ps.names)
								dep.addRequiredModelConditionAnyName(nm.c_str());
							break;
						case Sage::BinaryPrerequisiteSpec::PREREQ_DEP_REQUIRED_STATUS_ANY:
							for (const std::string &nm : ps.names)
								dep.addRequiredObjectStatusAnyName(nm.c_str());
							break;
						}
					}
				}
				if (!dep.isEmpty())
					RA3GameDependency::registerForTemplate(objKey, dep);
			}
			else
			{
				for (const Sage::BinaryPrerequisiteSpec &ps : item.prerequisites)
				{
					ProductionPrerequisite prereq;
					switch (ps.kind)
					{
					case Sage::BinaryPrerequisiteSpec::PREREQ_OBJECT:
					case Sage::BinaryPrerequisiteSpec::PREREQ_ANY_OBJECT:
					{
						ProductionPrerequisite prereq;
						Bool orPrev = FALSE;
						for (const std::string &nm : ps.names)
						{
							prereq.addUnitPrereq(AsciiString(nm.c_str()), orPrev);
							orPrev = TRUE;
						}
						tt->m_prereqInfo.push_back(prereq);
						break;
					}
					default:
						break;
					}
				}
			}
		}
		if (item.energyProduction != 0)
			gameObject.m_energyProduction = item.energyProduction;
		if (item.energyBonus != 0)
			gameObject.m_energyBonus = item.energyBonus;
		if (item.hasVisionRange)
			gameObject.m_visionInfo.m_visionRange = iniQuantizeNum(item.visionRange);
		if (item.hasShroudClearingRange)
			gameObject.m_visionInfo.m_shroudClearingRange = iniQuantizeNum(item.shroudClearingRange);
		gameObject.m_visionInfo.m_shroudClearingHeight = iniQuantizeNum(item.ra3ShroudClearingHeight);
		if (item.hasRA3VisionScanMultiplier)
			gameObject.m_visionInfo.m_scanMultiplier = iniQuantizeNum(item.ra3VisionScanMultiplier);
		if (item.hasRA3ReinvisibilityDelay)
			gameObject.m_reinvisibilityDelay = iniQuantizeNum(item.ra3ReinvisibilityDelay);
		gameObject.m_firedRecentlyTime = item.ra3FiredRecentlySec;

		// 7. ArmorSets, RA3WeaponSlots, WeaponSets
		if (!item.armorSets.empty())
		{
			if (TheRA3ArmorTemplateStore && TheNameKeyGenerator)
			{
				const NameKeyType objKey = TheNameKeyGenerator->nameToKey(tt->getName());
				TheRA3ArmorTemplateStore->clearTemplateArmorSets(objKey);
				for (const Sage::BinaryArmorSetSpec &asSpec : item.armorSets)
				{
					RA3ArmorTemplateSet as;
					for (const std::string &cn : asSpec.conditions)
					{
						const Int bit = RA3ArmorTemplateSet::flagFromName(cn.c_str());
						if (bit > 0)
							as.setConditionBit((RA3ArmorSetType)bit, TRUE);
					}
					as.setArmorTemplate(TheRA3ArmorTemplateStore->findArmorTemplate(asSpec.armorName.c_str()));
					as.setDamageFX((UnsignedInt)asSpec.ra3DamageFX);
					TheRA3ArmorTemplateStore->addTemplateArmorSet(objKey, as);
				}
			}
			else
			{
				if (tt->m_armorCopiedFromDefault == TRUE)
				{
					tt->m_armorCopiedFromDefault = FALSE;
					tt->m_armorTemplateSets.clear();
				}
				INI ini;
				std::string buf = std::string("Object ") + tt->getName().str() + "\n";
				for (const Sage::BinaryArmorSetSpec &asSpec : item.armorSets)
				{
					buf += "  ArmorSet\n    Conditions =";
					if (asSpec.conditions.empty())
						buf += " None";
					else
						for (const std::string &cn : asSpec.conditions)
							buf += " " + cn;
					buf += "\n    Armor = " + asSpec.armorName + "\n  End\n";
				}
				buf += "End\n";
				ini.loadFromMemory(tt->getName(), buf.c_str(), buf.size(), INI_LOAD_OVERWRITE, nullptr);
			}
		}
		for (const Sage::BinaryWeaponSlotSpec &wsSpec : item.ra3WeaponSlots)
		{
			RA3GameObjectTemplate::WeaponSlotSpec spec;
			spec.slotId = wsSpec.slotId;
			spec.isTurret = wsSpec.isTurret ? TRUE : FALSE;
			spec.interleaved = wsSpec.interleaved ? TRUE : FALSE;
			spec.criteria = wsSpec.criteria;
			spec.checkCombinedAttached = wsSpec.checkCombined ? TRUE : FALSE;
			for (const Sage::BinaryWeaponSlotEntrySpec &e : wsSpec.entries)
			{
				RA3GameObjectTemplate::WeaponSlotEntry ent;
				ent.ordering = e.ordering;
				ent.weaponName = e.weaponName.c_str();
				if (!e.upgradeName.empty())
					ent.upgradeName = e.upgradeName.c_str();
				assignAsciiVec(e.requiredStatuses, ent.requiredStatuses);
				assignAsciiVec(e.forbiddenStatuses, ent.forbiddenStatuses);
				spec.entries.push_back(std::move(ent));
			}
			gameObject.addWeaponSlot(spec, wsSpec.maxEngineSlots, wsSpec.slotChoice ? TRUE : FALSE);
		}
		if (!item.weaponSets.empty())
		{
			if (tt->m_weaponsCopiedFromDefault == TRUE)
			{
				tt->m_weaponsCopiedFromDefault = FALSE;
				tt->m_weaponTemplateSets.clear();
				gameObject.m_weaponTemplateSets.clear();
			}
			for (const Sage::BinaryWeaponSetSpec &wsSpec : item.weaponSets)
			{
				RA3WeaponTemplateSet ws;
				ws.m_thingTemplate = tt;
				for (const std::string &cn : wsSpec.conditions)
				{
					const Int bit = WeaponSetFlags::getSingleBitFromName(cn.c_str());
					if (bit >= 0)
						ws.m_types.set((WeaponSetType)bit, 1);
				}
				for (int s = 0; s < RA3_WEAPONSLOT_COUNT && s < 12; ++s)
				{
					if (!wsSpec.weapons[s].empty() && TheWeaponStore != nullptr)
						ws.m_template[s] = TheWeaponStore->findWeaponTemplate(AsciiString(wsSpec.weapons[s].c_str()));
					if (wsSpec.hasSlotOf[s])
					{
						ws.m_ra3SlotId[s] = wsSpec.slotId[s];
						if (wsSpec.isHardpoint[s])
							ws.m_ra3HardpointSlots |= (1u << s);
						else
							ws.m_ra3HardpointSlots &= ~(1u << s);
					}
				}
				for (const std::string &ind : wsSpec.independentSlots)
				{
					const int sIdx = indexInList(ind.c_str(), kBinderWeaponSlotNames);
					if (sIdx >= 0 && sIdx < RA3_WEAPONSLOT_COUNT)
						ws.m_independentSlots |= (1u << sIdx);
				}
				if (wsSpec.hasSlotGroups)
				{
					ws.m_ra3Grouped = TRUE;
					for (size_t g = 0; g < wsSpec.slotGroups.size() && g < RA3_WEAPONSLOT_COUNT; ++g)
						ws.m_ra3Group[g] = wsSpec.slotGroups[g];
					for (size_t c = 0; c < wsSpec.slotCriteria.size() && c < RA3_WEAPONSLOT_COUNT; ++c)
						ws.m_ra3Criteria[c] = wsSpec.slotCriteria[c];
				}
				ws.m_noInterleavedFiring = wsSpec.noInterleavedFiring ? TRUE : FALSE;
				gameObject.m_weaponTemplateSets.push_back(ws);
			}
			gameObject.m_weaponTemplateSetFinder.clear();
		}

		// 8. Modules (Early Behaviors -> Body -> AI [+ LocomotorSets] -> Main Behaviors -> ClientUpdates)
		if (item.bindLocomotorsAfterModuleIndex == 0)
		{
			if (!item.ra3LocomotorSets.empty())
				bindRA3LocomotorSetsToTemplate(tt, item.ra3LocomotorSets);
			if (!item.locomotorSets.empty())
				bindLocomotorSetsToTemplate(tt, item.locomotorSets);
		}
		for (size_t mIdx = 0; mIdx < item.modules.size(); ++mIdx)
		{
			const Sage::BinaryModuleSpec &ms = item.modules[mIdx];
			const AsciiString cls(CC3Modules::engineClass(ms.className.c_str()));
			const AsciiString tag(ms.moduleTag.c_str());
			const ModuleType modType = (ms.moduleType == 2) ? MODULETYPE_CLIENT_UPDATE : MODULETYPE_BEHAVIOR;
			ModuleInfo *targetMI = (ms.moduleType == 2) ? &tt->m_clientUpdateModuleInfo : &tt->m_behaviorModuleInfo;
			Bool isBody = FALSE;
			ModuleData *md = nullptr;

			switch (ms.kind)
			{
			case Sage::BinaryModuleSpec::MOD_BODY:
			{
				isBody = TRUE;
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md)
					throw INI_INVALID_DATA;
				if (!ms.body.isInactive && !ms.body.isRA3PropBody)
				{
					if (ms.body.isRA3Body)
					{
						RA3ActiveBodyModuleData *ab = static_cast<RA3ActiveBodyModuleData *>(md);
						ab->m_maxHealth = iniQuantizeNum(ms.body.maxHealth);
						ab->m_initialHealth = iniQuantizeNum(ms.body.initialHealth);
						if (ms.body.hasDamagedPct)
							ab->m_maxHealthDamagedPercentage = ms.body.damagedPctFrac;
						if (ms.body.hasReallyDamagedPct)
							ab->m_maxHealthReallyDamagedPercentage = ms.body.reallyDamagedPctFrac;
						for (const auto &dr : ms.body.damageRangeModifiers)
						{
							RA3ActiveBodyDamageRangeModifier entry;
							entry.m_min = iniQuantizeNum(dr.minFrac);
							entry.m_max = iniQuantizeNum(dr.maxFrac);
							entry.m_attributeModifier = dr.attributeModifier.c_str();
							ab->m_damageRangeModifiers.push_back(entry);
						}
						ab->m_dodgePercent = ms.body.dodgePercent;
						ab->m_enteringDamagedTransitionTime = msToFramesDuration(ms.body.enteringDamagedTransitionMs);
						ab->m_enteringReallyDamagedTransitionTime = msToFramesDuration(ms.body.enteringReallyDamagedTransitionMs);
						if (!ms.body.grabObject.empty())
							ab->m_grabObject = ms.body.grabObject.c_str();
						if (!ms.body.healingBuffFX.empty() && TheSageFXListStore)
							ab->m_healingBuffFX = TheSageFXListStore->findFXList(ms.body.healingBuffFX.c_str());
						if (!ms.body.damagedAttributeModifier.empty())
							ab->m_damagedAttributeModifier = ms.body.damagedAttributeModifier.c_str();
						if (!ms.body.reallyDamagedAttributeModifier.empty())
							ab->m_reallyDamagedAttributeModifier = ms.body.reallyDamagedAttributeModifier.c_str();
						ab->m_cheerRadius = ms.body.cheerRadius;
						ab->m_removeUpgradesOnDeath = ms.body.removeUpgradesOnDeath ? TRUE : FALSE;
						ab->m_burningDeathBehavior = ms.body.burningDeathBehavior ? TRUE : FALSE;
						if (!ms.body.burningDeathFX.empty() && TheSageFXListStore)
							ab->m_burningDeathFX = TheSageFXListStore->findFXList(ms.body.burningDeathFX.c_str());
						if (!ms.body.secondChanceUpgrade.empty())
							ab->m_secondChanceUpgrade = ms.body.secondChanceUpgrade.c_str();
						ab->m_secondChanceHeal = ms.body.secondChanceHeal;
						for (const auto &dt : ms.body.kwDamageTriggers)
						{
							KWDamageTriggerSpec spec;
							spec.m_healthLevelBelowPercent = iniQuantizeNum(dt.healthLevelBelowPercent);
							if (!dt.removeUpgrade.empty())
								spec.m_removeUpgrade = dt.removeUpgrade.c_str();
							assignAsciiVec(dt.removeStatus, spec.m_removeStatus);
							ab->m_kwDamageTriggers.push_back(std::move(spec));
						}
					}
					else if (!ms.body.isCC3Shield)
					{
						ActiveBodyModuleData *ab = static_cast<ActiveBodyModuleData *>(md);
						ab->m_maxHealth = iniQuantizeNum(ms.body.maxHealth);
						ab->m_initialHealth = iniQuantizeNum(ms.body.initialHealth);
					}
					if (ms.body.isCC3Shield)
					{
						{
							RA3ShieldBodyModuleData *sb = static_cast<RA3ShieldBodyModuleData *>(md);
							sb->m_shieldAmount = iniQuantizeNum(ms.body.shieldAmount);
							if (!ms.body.shieldArmor.empty())
								sb->m_shieldArmor = ms.body.shieldArmor.c_str();
							sb->m_rechargeIdleTime = msToFramesDuration(ms.body.shieldRechargeMs);
							if (!ms.body.shieldActiveModelCondition.empty())
								sb->m_activeCondition = ModelConditionFlags::getSingleBitFromName(ms.body.shieldActiveModelCondition.c_str());
							if (!ms.body.shieldEnabledFX.empty() && TheSageFXListStore)
								sb->m_enabledFX = TheSageFXListStore->findFXList(ms.body.shieldEnabledFX.c_str());
							if (!ms.body.shieldDepleteFX.empty() && TheSageFXListStore)
								sb->m_depleteFX = TheSageFXListStore->findFXList(ms.body.shieldDepleteFX.c_str());
							if (!ms.body.shieldRechargeEndFX.empty() && TheSageFXListStore)
								sb->m_rechargeEndFX = TheSageFXListStore->findFXList(ms.body.shieldRechargeEndFX.c_str());
							if (!ms.body.shieldTakeDamageFX.empty() && TheSageFXListStore)
								sb->m_takeDamageFX = TheSageFXListStore->findFXList(ms.body.shieldTakeDamageFX.c_str());
						}
					}
				}
				break;
			}
			case Sage::BinaryModuleSpec::MOD_EMPTY:
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, modType, tag);
				break;
			case Sage::BinaryModuleSpec::MOD_RA3_BEZIER_PROJECTILE:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				RA3BezierProjectileUpdateModuleData *bp = static_cast<RA3BezierProjectileUpdateModuleData *>(md);
				const Sage::BinaryRA3BezierProjectileSpec &ps = *static_cast<const Sage::BinaryRA3BezierProjectileSpec *>(ms.ext.get());
				bp->m_firstHeight = iniQuantizeNum(ps.firstHeight);
				bp->m_secondHeight = iniQuantizeNum(ps.secondHeight);
				if (ps.hasFirstHeightMax)
					bp->m_firstHeightMax = iniQuantizeNum(ps.firstHeightMax);
				if (ps.hasSecondHeightMax)
					bp->m_secondHeightMax = iniQuantizeNum(ps.secondHeightMax);
				bp->m_firstPercentIndent = iniQuantizeNum(ps.firstPercentIndentPct) / 100.0f;
				bp->m_secondPercentIndent = iniQuantizeNum(ps.secondPercentIndentPct) / 100.0f;
				if (ps.hasRA3PercentIndentRaw)
				{
					bp->m_ra3FirstPercentIndentRaw = ps.ra3FirstPercentIndentRaw;
					bp->m_ra3SecondPercentIndentRaw = ps.ra3SecondPercentIndentRaw;
				}
				bp->m_ignoreTerrainHeight = ps.ignoreTerrainHeight ? TRUE : FALSE;
				bp->m_firstPercentHeight = ps.firstPercentHeight;
				bp->m_secondPercentHeight = ps.secondPercentHeight;
				bp->m_flightPathAdjustDistPerFrame = velocityToPerFrame(ps.flightPathAdjustDistPerSec);
				if (ps.hasRA3FlightPathAdjustRaw)
					bp->m_ra3FlightPathAdjustRaw = ps.ra3FlightPathAdjustRaw;
				bp->m_dontTrackTarget = ps.dontTrackTarget ? TRUE : FALSE;
				bp->m_adjustStraightOnly = ps.adjustStraightOnly ? TRUE : FALSE;
				bp->m_maxPathPoints = ps.maxPathPoints;
				if (ps.accelerationPerSecSq > 0.0f)
					bp->m_acceleration = accelToPerFrameSq(ps.accelerationPerSecSq);
				if (ps.curveFlattenMinDist > 0.0f)
					bp->m_curveFlattenMinDist = iniQuantizeNum(ps.curveFlattenMinDist);
				bp->m_fireStraightThenCurve = ps.fireStraightThenCurve ? TRUE : FALSE;
				bp->m_straightDistance = ps.straightDistance;
				if (ps.sidewaysDrift != 0.0f)
					bp->m_sidewaysDrift = iniQuantizeNum(ps.sidewaysDrift);
				bp->m_pingPongSidewaysDrift = ps.pingPongSidewaysDrift ? TRUE : FALSE;
				bp->m_orientToFlightPath = ps.orientToFlightPath ? TRUE : FALSE;
				bp->m_tumbleRandomly = ps.tumbleRandomly ? TRUE : FALSE;
				bp->m_crushStyle = ps.crushStyle ? TRUE : FALSE;
				bp->m_dontSetNoAttackStatus = ps.dontSetNoAttackStatus ? TRUE : FALSE;
				bp->m_torpedo = ps.torpedo ? TRUE : FALSE;
				bp->m_detonateCallsKill = ps.detonateCallsKill ? TRUE : FALSE;
				bp->m_noDetonate = ps.noDetonate ? TRUE : FALSE;
				bp->m_dieOnImpact = ps.dieOnImpact ? TRUE : FALSE;
				bp->m_dontDieOnDetonate = ps.dontDieOnDetonate ? TRUE : FALSE;
				bp->m_detonateOnApex = ps.detonateOnApex ? TRUE : FALSE;
				bp->m_onlyOnCollision = ps.onlyOnCollision ? TRUE : FALSE;
				bp->m_ignoreContactPoints = ps.ignoreContactPoints ? TRUE : FALSE;
				bp->m_useAttachPosOnVictim = ps.useAttachPosOnVictim ? TRUE : FALSE;
				bp->m_targetVectorOffset = ps.targetVectorOffset;
				bp->m_targetOffsetAlongVec = ps.targetOffsetAlongVec ? TRUE : FALSE;
				if (ps.maxDistanceToTravel > 0.0f)
				{
					bp->m_maxDistanceToTravel = ps.maxDistanceToTravel;
					if (!ps.maxDistanceReachedFX.empty() && TheSageFXListStore)
						bp->m_maxDistanceReachedFX = TheSageFXListStore->findFXList(ps.maxDistanceReachedFX.c_str());
				}
				if (!ps.groundHitFX.empty() && TheSageFXListStore)
					bp->m_groundHitFX = TheSageFXListStore->findFXList(ps.groundHitFX.c_str());
				if (!ps.groundHitWeapon.empty() && TheWeaponStore)
					bp->m_groundHitWeapon = TheWeaponStore->findWeaponTemplate(AsciiString(ps.groundHitWeapon.c_str()));
				bp->m_bounceCount = ps.bounceCount;
				if (ps.bounceCount > 0)
				{
					bp->m_bounceDistance = ps.bounceDistance;
					bp->m_bounceFirstHeight = ps.bounceFirstHeight;
					bp->m_bounceSecondHeight = ps.bounceSecondHeight;
					bp->m_bounceFirstPercentIndent = ps.bounceFirstPercentIndent;
					bp->m_bounceSecondPercentIndent = ps.bounceSecondPercentIndent;
					if (!ps.groundBounceFX.empty() && TheSageFXListStore)
						bp->m_groundBounceFX = TheSageFXListStore->findFXList(ps.groundBounceFX.c_str());
					if (!ps.groundBounceWeapon.empty() && TheWeaponStore)
						bp->m_groundBounceWeapon = TheWeaponStore->findWeaponTemplate(AsciiString(ps.groundBounceWeapon.c_str()));
				}
				if (ps.hasFinalStuckTime)
					bp->m_finalStuckTime = msToFramesDuration(ps.finalStuckTimeMs);
				if (ps.hasPreLandingStateTime)
					bp->m_preLandingStateTime = msToFramesDuration(ps.preLandingStateTimeMs);
				bp->m_preLandingSeconds = ps.preLandingSeconds;
				break;
			}
			case Sage::BinaryModuleSpec::MOD_DUMB_PROJECTILE:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md)
					throw INI_INVALID_DATA;
				DumbProjectileBehaviorModuleData *dp = static_cast<DumbProjectileBehaviorModuleData *>(md);
				const Sage::BinaryDumbProjectileSpec &ps = ms.dumbProjectile;
				dp->m_firstHeight = iniQuantizeNum(ps.firstHeight);
				dp->m_secondHeight = iniQuantizeNum(ps.secondHeight);
				dp->m_firstPercentIndent = iniQuantizeNum(ps.firstPercentIndentPct) / 100.0f;
				dp->m_secondPercentIndent = iniQuantizeNum(ps.secondPercentIndentPct) / 100.0f;
				dp->m_flightPathAdjustDistPerFrame = velocityToPerFrame(ps.flightPathAdjustDistPerSec);
				dp->m_orientToFlightPath = ps.orientToFlightPath ? TRUE : FALSE;
				dp->m_tumbleRandomly = ps.tumbleRandomly ? TRUE : FALSE;
				dp->m_detonateCallsKill = ps.detonateCallsKill ? TRUE : FALSE;
				break;
			}
			case Sage::BinaryModuleSpec::MOD_RA3_PROJECTILE_UPDATE:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md)
					throw INI_INVALID_DATA;
				RA3ProjectileUpdateModuleData *pu = static_cast<RA3ProjectileUpdateModuleData *>(md);
				const Sage::BinaryRA3ProjectileUpdateSpec &ps = ms.ra3Projectile;
				pu->m_stateMachine = ps.stateMachine;
				pu->m_minDetonationHeight = ps.minDetonationHeight;
				pu->m_minTargetDistance = ps.minTargetDistance;
				pu->m_launchAtTargetPos = ps.launchAtTargetPos ? TRUE : FALSE;
				pu->m_bombFall = ps.bombFall ? TRUE : FALSE;
				if (ps.bombFall)
				{
					pu->m_bombInitialSpeed = ps.bombInitialSpeed;
					pu->m_bombAccel = ps.bombAccel;
					pu->m_bombTerminal = ps.bombTerminal;
					pu->m_bombForwardDamping = ps.bombForwardDamping;
					pu->m_bombRotSpeed = ps.bombRotSpeed;
					pu->m_bombTerminalRot = ps.bombTerminalRot;
				}
				pu->m_straightLine = ps.straightLine ? TRUE : FALSE;
				if (ps.stateMachine == 1)
				{
					pu->m_lineMuzzle = ps.lineMuzzle;
					pu->m_lineAccel = ps.lineAccel;
					pu->m_lineTerminal = ps.lineTerminal;
				}
				if (!ps.projectilePath.empty())
					pu->m_projectilePath = ps.projectilePath.c_str();
				pu->m_splineVelocity = ps.splineVelocity;
				pu->m_splineRange = ps.splineRange;
				pu->m_splineGravity = ps.splineGravity;
				pu->m_firstHeight = iniQuantizeNum(ps.firstHeight);
				pu->m_secondHeight = iniQuantizeNum(ps.secondHeight);
				pu->m_firstPercentIndent = iniQuantizeNum(ps.firstPercentIndentPct) / 100.0f;
				pu->m_secondPercentIndent = iniQuantizeNum(ps.secondPercentIndentPct) / 100.0f;
				pu->m_flightPathAdjustDistPerFrame = velocityToPerFrame(ps.flightPathAdjustDistPerSec);
				pu->m_orientToFlightPath = ps.orientToFlightPath ? TRUE : FALSE;
				pu->m_tumbleRandomly = ps.tumbleRandomly ? TRUE : FALSE;
				pu->m_detonateCallsKill = ps.detonateCallsKill ? TRUE : FALSE;
				break;
			}
			case Sage::BinaryModuleSpec::MOD_PHYSICS:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md)
					throw INI_INVALID_DATA;
				ZHPhysicsBehaviorModuleData *pb = static_cast<ZHPhysicsBehaviorModuleData *>(md);
				const Sage::BinaryPhysicsSpec &ps = ms.physics;
				pb->m_mass = iniQuantizeNum(ps.mass);
				pb->m_killWhenRestingOnGround = ps.killWhenRestingOnGround ? TRUE : FALSE;
				if (ps.hasMinFallHeightForDamage && TheGlobalData)
					pb->m_minFallSpeedForDamage = (Real)sqrt(fabs(2.0f * TheGlobalData->m_gravity * iniQuantizeNum(ps.minFallHeightForDamage)));
				break;
			}
			case Sage::BinaryModuleSpec::MOD_RA3_PHYSICS_BEHAVIOR:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md)
					throw INI_INVALID_DATA;
				RA3PhysicsBehaviorModuleData *pb = static_cast<RA3PhysicsBehaviorModuleData *>(md);
				const Sage::BinaryPhysicsSpec &ps = ms.physics;
				pb->m_old.m_mass = iniQuantizeNum(ps.mass);
				if (ps.hasShockTimes)	// (whole frames, cut: 7CE130, 7D64E0)
				{
					pb->m_shockStunnedTimeLow = (UnsignedInt)(ps.shockTimes[0] * (Real)LOGICFRAMES_PER_SECOND);
					pb->m_shockStunnedTimeHigh = (UnsignedInt)(ps.shockTimes[1] * (Real)LOGICFRAMES_PER_SECOND);
					pb->m_shockStandingTime = (UnsignedInt)(ps.shockTimes[2] * (Real)LOGICFRAMES_PER_SECOND);
				}
				pb->m_gravityMultiplier = iniQuantizeNum(ps.gravityMult);
				pb->m_killWhenRestingOnGround = ps.killWhenRestingOnGround ? TRUE : FALSE;
				if (ps.hasMinFallHeightForDamage && TheGlobalData)
					pb->m_old.m_minFallSpeedForDamage = (Real)sqrt(fabs(2.0f * TheGlobalData->m_gravity * iniQuantizeNum(ps.minFallHeightForDamage)));
				if (ps.hasCurveHeights)
				{
					pb->m_shape.firstHeight = iniQuantizeNum(ps.firstHeight);
					pb->m_shape.secondHeight = iniQuantizeNum(ps.secondHeight);
				}
				if (ps.hasCurveIndents)
				{
					pb->m_shape.firstIndent = iniQuantizeNum(ps.firstIndent);
					pb->m_shape.secondIndent = iniQuantizeNum(ps.secondIndent);
				}
				if (ps.hasBounceHeights)
				{
					pb->m_shape.bounceFirstHeight = iniQuantizeNum(ps.bounceFirstHeight);
					pb->m_shape.bounceSecondHeight = iniQuantizeNum(ps.bounceSecondHeight);
				}
				if (ps.hasBounceIndents)
				{
					pb->m_shape.bounceFirstIndent = iniQuantizeNum(ps.bounceFirstIndent);
					pb->m_shape.bounceSecondIndent = iniQuantizeNum(ps.bounceSecondIndent);
				}
				if (ps.hasCurvePercentHeights)
				{
					pb->m_shape.firstPercentHeight = iniQuantizeNum(ps.firstPercentHeight);
					pb->m_shape.secondPercentHeight = iniQuantizeNum(ps.secondPercentHeight);
				}
				if (ps.curveFlattenMinDist != 0.0f)
					pb->m_shape.flattenMinDist = iniQuantizeNum(ps.curveFlattenMinDist);
				if (ps.ignoreTerrainHeight)
					pb->m_shape.ignoreTerrainHeight = true;
				pb->m_tumbleRandomly = ps.tumbleRandomly ? TRUE : FALSE;
				if (ps.hasMaxRotationVelocity)
				{
					pb->m_maxRotationVelocity[0] = iniQuantizeNum(ps.maxRotX);
					pb->m_maxRotationVelocity[1] = iniQuantizeNum(ps.maxRotY);
					pb->m_maxRotationVelocity[2] = iniQuantizeNum(ps.maxRotZ);
				}
				pb->m_orientToFlightPath = ps.orientToFlightPath ? TRUE : FALSE;
				pb->m_ra3AllowBouncing = ps.allowBouncing ? TRUE : FALSE;
				pb->m_bounceCount = ps.bounceCount;
				if (ps.hasBounceDistance)
					pb->m_bounceDistance = iniQuantizeNum(ps.bounceDistance);
				if (!ps.groundHitFX.empty() && TheSageFXListStore)
					pb->m_groundHitFX = TheSageFXListStore->findFXList(ps.groundHitFX.c_str());
				if (!ps.groundBounceFX.empty() && TheSageFXListStore)
					pb->m_groundBounceFX = TheSageFXListStore->findFXList(ps.groundBounceFX.c_str());
				break;
			}
			case Sage::BinaryModuleSpec::MOD_DIE_MUX_ONLY:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md)
					throw INI_INVALID_DATA;
				if (ms.className == "RA3DestroyDie" || ms.className == "RA3CrushDie")
				{
					RA3DieModuleData *dd = static_cast<RA3DieModuleData *>(md);
					bindRA3DieMuxData(ms.dieMux, dd->m_dieMuxData);
				}
				else
				{
					DieModuleData *dd = static_cast<DieModuleData *>(md);
					bindZHDieMuxData(ms.dieMux, dd->m_dieMuxData);
				}
				break;
			}
			case Sage::BinaryModuleSpec::MOD_RA3_FXLIST_BEHAVIOR:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md)
					throw INI_INVALID_DATA;
				RA3FXListBehaviorModuleData *fxb = static_cast<RA3FXListBehaviorModuleData *>(md);
				fxb->m_hasDieMux = ms.fxListDie.hasDieMux ? TRUE : FALSE;
				if (ms.fxListDie.hasDieMux)
					bindRA3DieMuxData(ms.fxListDie.dieMux, fxb->m_dieMuxData);
				for (const auto &es : ms.fxListDie.ra3Events)
				{
					RA3FXListBehaviorModuleData::Event ev;
					ev.index = es.index;
					if (!es.fxName.empty() && TheSageFXListStore)
						ev.fx = TheSageFXListStore->findFXList(es.fxName.c_str());
					ev.orientToObject = es.orientToObject ? TRUE : FALSE;
					ev.minThreshold = es.minThreshold;
					ev.maxThreshold = es.maxThreshold;
					ev.direction = es.direction;
					ev.forceObject = es.forceObject ? TRUE : FALSE;
					fxb->m_events.push_back(std::move(ev));
				}
				break;
			}
			case Sage::BinaryModuleSpec::MOD_RA3_SQUISH_COLLIDE:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md)
					throw INI_INVALID_DATA;
				RA3SquishCollideModuleData *sq = static_cast<RA3SquishCollideModuleData *>(md);
				sq->m_crushAnimTime = msToFramesDuration(ms.squishCollide.crushAnimTimeMs);
				sq->m_crushKillDelayMs = ms.squishCollide.crushKillDelayMs;
				sq->m_useDirectionCheck = ms.squishCollide.useDirectionCheck ? TRUE : FALSE;
				sq->m_useVehicleStyleCrush = ms.squishCollide.useVehicleStyleCrush ? TRUE : FALSE;
				sq->m_allowAllyCrush = ms.squishCollide.allowAllyCrush ? TRUE : FALSE;
				sq->m_levelZeroSquish = ms.squishCollide.levelZeroSquish ? TRUE : FALSE;
				break;
			}
			case Sage::BinaryModuleSpec::MOD_FXLIST_DIE:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md)
					throw INI_INVALID_DATA;
				FXListDieModuleData *fxd = static_cast<FXListDieModuleData *>(md);
				if (!ms.fxListDie.deathFXName.empty() && TheFXListStore)
					fxd->m_defaultDeathFX = TheFXListStore->findFXList(ms.fxListDie.deathFXName.c_str());
				fxd->m_orientToObject = ms.fxListDie.orientToObject ? TRUE : FALSE;
				if (ms.fxListDie.hasDieMux)
					bindZHDieMuxData(ms.fxListDie.dieMux, fxd->m_dieMuxData);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_LIFETIME:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md)
					throw INI_INVALID_DATA;
				if (ms.className == "RA3LifetimeUpdate")
				{
					RA3LifetimeUpdateModuleData *lt = static_cast<RA3LifetimeUpdateModuleData *>(md);
					lt->m_minFrames = msToFramesDuration(ms.lifetime.minLifetimeMs);
					lt->m_maxFrames = msToFramesDuration(ms.lifetime.maxLifetimeMs);
					if (ms.lifetime.hasR4)
					{
						lt->m_minFramesR4 = msToFramesDuration(ms.lifetime.minLifetimeR4Ms);
						lt->m_maxFramesR4 = msToFramesDuration(ms.lifetime.maxLifetimeR4Ms);
					}
					if (!ms.lifetime.ra3DeathType.empty())
					{
						const int dt = indexInList(ms.lifetime.ra3DeathType.c_str(), kBinderDeathNames);
						if (dt >= 0)
							lt->m_deathType = (DeathType)dt;
					}
					lt->m_deathNone = ms.lifetime.ra3DeathNone ? TRUE : FALSE;
					lt->m_ignoreProjectileState = ms.lifetime.ra3IgnoreProjectileState ? TRUE : FALSE;
					if (!ms.lifetime.ra3CountdownSound.empty())
						lt->m_countdownSound = ms.lifetime.ra3CountdownSound.c_str();
					if (!ms.lifetime.ra3CountdownCompleteSound.empty())
						lt->m_countdownCompleteSound = ms.lifetime.ra3CountdownCompleteSound.c_str();
					lt->m_countdownCompleteLeadFrames = ms.lifetime.ra3CountdownCompleteLeadFrames;
					lt->m_countdownIntervalFrames = ms.lifetime.ra3CountdownIntervalFrames;
					lt->m_countdownPlays = ms.lifetime.ra3CountdownPlays;
				}
				else
				{
					LifetimeUpdateModuleData *lt = static_cast<LifetimeUpdateModuleData *>(md);
					lt->m_minFrames = msToFramesDuration(ms.lifetime.minLifetimeMs);
					lt->m_maxFrames = msToFramesDuration(ms.lifetime.maxLifetimeMs);
				}
				break;
			}
			case Sage::BinaryModuleSpec::MOD_FIRE_WEAPON_COLLIDE:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md)
					throw INI_INVALID_DATA;
				RA3FireWeaponCollideModuleData *fwc = static_cast<RA3FireWeaponCollideModuleData *>(md);
				const Sage::BinaryFireWeaponCollideSpec &fc = ms.fireWeaponCollide;
				if (!fc.weaponName.empty() && TheWeaponStore)
					fwc->m_weapon = TheWeaponStore->findWeaponTemplate(AsciiString(fc.weaponName.c_str()));
				fwc->m_where = fc.where;
				fwc->m_fireOnce = fc.fireOnce ? TRUE : FALSE;
				fwc->m_destroySelf = fc.destroySelf ? TRUE : FALSE;
				fwc->m_notProducer = fc.notProducer ? TRUE : FALSE;
				for (const std::string &s : fc.requiredStatus) fwc->m_requiredStatus.push_back(AsciiString(s.c_str()));
				for (const std::string &s : fc.forbiddenStatus) fwc->m_forbiddenStatus.push_back(AsciiString(s.c_str()));
				fwc->m_ra3Own = fc.ra3Own ? TRUE : FALSE;
				fwc->m_ra3MustBeMoving = fc.ra3MustBeMoving ? TRUE : FALSE;
				fwc->m_onlyWhileMoving = fc.onlyWhileMoving ? TRUE : FALSE;
				fwc->m_whenBeingCrushed = fc.whenBeingCrushed ? TRUE : FALSE;
				fwc->m_onlyFrontCollides = fc.onlyFrontCollides ? TRUE : FALSE;
				fwc->m_disableWhileFiring = fc.disableWhileFiring ? TRUE : FALSE;
				fwc->m_notWhileAttacking = fc.notWhileAttacking ? TRUE : FALSE;
				fwc->m_checkAimDelta = fc.checkAimDelta ? TRUE : FALSE;
				fwc->m_enemiesOnly = fc.enemiesOnly ? TRUE : FALSE;
				fwc->m_stanceOnlyWhileStationary = fc.stanceOnlyWhileStationary ? TRUE : FALSE;
				if (!fc.forbiddenStance.empty()) fwc->m_forbiddenStance = fc.forbiddenStance.c_str();
				if (fc.hasFiringInterval) fwc->m_firingInterval = msToFramesDuration(fc.firingIntervalMs);
				fwc->m_firingIntervalR4 = fc.firingIntervalR4;
				if (!fc.disableType.empty())
				{
					if (_stricmp(fc.disableType.c_str(), "TEMPORARILY_BUSY") == 0)
						fwc->m_disableType = -2;
					else if (_stricmp(fc.disableType.c_str(), "NONE") != 0 && _stricmp(fc.disableType.c_str(), "DEFAULT") != 0)
					{
						Int bit = DisabledMaskType::getSingleBitFromName(fc.disableType.c_str());
						if (bit < 0)
						{
							const std::string full = "DISABLED_" + fc.disableType;
							bit = DisabledMaskType::getSingleBitFromName(full.c_str());
						}
						fwc->m_disableType = bit;
					}
					else
						fwc->m_disableType = -1;
				}
				if (fc.hasDisableDuration) fwc->m_disableDuration = msToFramesDuration(fc.disableDurationMs);
				if (fc.hasAimDirection) fwc->m_aimDirection = degToRad(fc.aimDirectionDeg);
				if (fc.hasAcceptableAimDelta) fwc->m_acceptableAimDelta = degToRad(fc.acceptableAimDeltaDeg);
				if (!fc.targetFilter.empty()) fwc->m_targetFilter.parseString(fc.targetFilter.c_str());
				break;
			}
			case Sage::BinaryModuleSpec::MOD_FIRE_WEAPON_WHEN_DEAD:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md)
					throw INI_INVALID_DATA;
				if (ms.className == "RA3FireWeaponWhenDeadBehavior")
				{
					RA3FireWeaponWhenDeadBehaviorModuleData *fwwd = static_cast<RA3FireWeaponWhenDeadBehaviorModuleData *>(md);
					if (!ms.fireWeaponWhenDead.deathWeaponName.empty() && TheWeaponStore)
						fwwd->m_deathWeapon = TheWeaponStore->findWeaponTemplate(AsciiString(ms.fireWeaponWhenDead.deathWeaponName.c_str()));
					fwwd->m_initiallyActive = ms.fireWeaponWhenDead.startsActive ? TRUE : FALSE;
					bindRA3DieMuxData(ms.fireWeaponWhenDead.dieMux, fwwd->m_dieMuxData);
					bindRA3UpgradeMuxData(ms.fireWeaponWhenDead.upgradeMux, fwwd->m_upgradeMuxData);
					fwwd->m_atDestination = ms.fireWeaponWhenDead.ra3AtDestination ? TRUE : FALSE;
					fwwd->m_killerIsSource = ms.fireWeaponWhenDead.ra3KillerIsSource ? TRUE : FALSE;
					fwwd->m_fireAtGround = ms.fireWeaponWhenDead.ra3FireAtGround ? TRUE : FALSE;
					for (const std::string &kn : ms.fireWeaponWhenDead.ra3FocusFireKindOf)
					{
						const Int bit = KindOfMaskType::getSingleBitFromName(kn.c_str());
						if (bit >= 0)
							fwwd->m_focusFireKindOf.set((KindOfType)bit);
					}
					for (const auto &fc : ms.fireWeaponWhenDead.ra3FireChance)
						fwwd->m_fireChance.push_back(std::make_pair((Int)fc.first, parseDeathTypeFlagsSpec(fc.second)));
				}
				else
				{
					FireWeaponWhenDeadBehaviorModuleData *fwwd = static_cast<FireWeaponWhenDeadBehaviorModuleData *>(md);
					if (!ms.fireWeaponWhenDead.deathWeaponName.empty() && TheWeaponStore)
						fwwd->m_deathWeapon = TheWeaponStore->findWeaponTemplate(AsciiString(ms.fireWeaponWhenDead.deathWeaponName.c_str()));
					fwwd->m_initiallyActive = ms.fireWeaponWhenDead.startsActive ? TRUE : FALSE;
					bindZHDieMuxData(ms.fireWeaponWhenDead.dieMux, fwwd->m_dieMuxData);
					bindZHUpgradeMuxData(ms.fireWeaponWhenDead.upgradeMux, fwwd->m_upgradeMuxData);
				}
				break;
			}
			case Sage::BinaryModuleSpec::MOD_RA3_WEAPONSET_UPDATE:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md)
					throw INI_INVALID_DATA;
				RA3WeaponSetUpdateModuleData *wsu = static_cast<RA3WeaponSetUpdateModuleData *>(md);
				for (const std::string &un : ms.weaponSetUpgrade.weaponUpgrades)
				{
					RA3WeaponSetUpdateModuleData::Entry e;
					e.upgradeName = un.c_str();
					wsu->m_weaponUpgrades.push_back(std::move(e));
				}
				break;
			}
			case Sage::BinaryModuleSpec::MOD_INVISIBILITY_STEALTH:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md)
					throw INI_INVALID_DATA;
				StealthUpdateModuleData *su = static_cast<StealthUpdateModuleData *>(md);
				su->m_stealthDelay = 0;
				su->m_innateStealth = FALSE;
				su->m_grantedBySpecialPower = TRUE;
				su->m_grantKeptOnCommands = TRUE;
				if (ms.invisStealth.friendlyOpacityFull)
				{
					su->m_friendlyOpacityMin = 1.0f;
					su->m_friendlyOpacityMax = 1.0f;
				}
				su->m_stealthLevel = STEALTH_NOT_WHILE_FIRING_PRIMARY | STEALTH_NOT_WHILE_FIRING_SECONDARY | STEALTH_NOT_WHILE_FIRING_TERTIARY;
				su->m_cc3Camouflage = ms.invisStealth.ra3Camouflage ? TRUE : FALSE;
				break;
			}
			case Sage::BinaryModuleSpec::MOD_AUDIO_LOOP_CLIENT:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_CLIENT_UPDATE, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				RA3ModelConditionAudioLoopClientBehaviorModuleData *al = static_cast<RA3ModelConditionAudioLoopClientBehaviorModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinaryAudioLoopClientSpec *>(ms.ext.get());
				for (const auto &es : src.entries)
				{
					RA3ModelConditionAudioLoopClientBehaviorModuleData::Entry e;
					if (!es.sound.empty() && _stricmp(es.sound.c_str(), "NoSound") != 0)
						e.sound = es.sound.c_str();
					bindModelConditions(es.requiredFlags, e.required);
					bindModelConditions(es.excludedFlags, e.excluded);
					al->m_entries.push_back(std::move(e));
				}
				break;
			}
			case Sage::BinaryModuleSpec::MOD_LARGE_GROUP_AUDIO_CLIENT:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_CLIENT_UPDATE, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				RA3LargeGroupAudioClientUpdateModuleData *lg = static_cast<RA3LargeGroupAudioClientUpdateModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinaryAudioLoopClientSpec *>(ms.ext.get());
				lg->m_largeGroupWeight = src.largeGroupWeight > 0 ? src.largeGroupWeight : 1;
				lg->m_largeGroupKeys.assign(src.largeGroupKeys.begin(), src.largeGroupKeys.end());
				break;
			}
			case Sage::BinaryModuleSpec::MOD_ANIM_SOUND_CLIENT:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_CLIENT_UPDATE, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				RA3AnimationSoundClientBehaviorModuleData *as = static_cast<RA3AnimationSoundClientBehaviorModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinaryAnimationSoundClientSpec *>(ms.ext.get());
				as->m_maxUpdateRangeCap = iniQuantizeNum(src.maxUpdateRangeCap);
				for (const auto &es : src.entries)
				{
					RA3AnimationSoundClientBehaviorModuleData::Entry e;
					e.sound = es.sound.c_str();
					e.anim = es.anim;
					bindModelConditions(es.requiredFlags, e.required);
					bindModelConditions(es.excludedFlags, e.excluded);
					e.frames = es.frames;
					as->m_entries.push_back(std::move(e));
				}
				break;
			}
			case Sage::BinaryModuleSpec::MOD_SOUND_SELECTOR_CLIENT:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_CLIENT_UPDATE, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				RA3SoundSelectorClientUpdateModuleData *ss = static_cast<RA3SoundSelectorClientUpdateModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinarySoundSelectorClientSpec *>(ms.ext.get());
				for (const auto &os : src.overrides)
				{
					RA3SoundSelectorClientUpdateModuleData::Override ov;
					bindModelConditions(os.requiredFlags, ov.required);
					bindModelConditions(os.excludedFlags, ov.excluded);
					assignAsciiVec(os.reqUpgrades, ov.reqUpgrades);
					assignAsciiVec(os.excUpgrades, ov.excUpgrades);
					if (os.hasChance)
					{
						ov.hasChance = TRUE;
						ov.chance = iniQuantizeNum(os.chance);
					}
					ov.rerollEveryFrame = os.rerollEveryFrame ? TRUE : FALSE;
					if (os.hasVoicePriority)
					{
						ov.hasVoicePriority = TRUE;
						ov.voicePriorityOverride = os.voicePriorityOverride;
					}
					for (const auto &sp : os.sounds)
					{
						AudioEventRTS sound;
						sound.setEventName(sp.second.c_str());
						ov.sounds[AsciiString(sp.first.c_str())] = sound;
					}
					for (const auto &ep : os.evaEvents)
					{
						ov.evaEvents[AsciiString(ep.first.c_str())] =
							(!ep.second.empty() && _stricmp(ep.second.c_str(), "NoEva") != 0)
							? AsciiString(ep.second.c_str())
							: AsciiString::TheEmptyString;
					}
					ss->m_overrides.push_back(std::move(ov));
				}
				break;
			}
			case Sage::BinaryModuleSpec::MOD_EVA_ANNOUNCE_CLIENT:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_CLIENT_UPDATE, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				const auto &src = *static_cast<const Sage::BinaryEvaAnnounceClientSpec *>(ms.ext.get());
				if (cls.compareNoCase("RA3EvaAnnounceSpecialPowerReadyClientUpdate") == 0)
				{
					RA3EvaAnnounceSpecialPowerReadyClientUpdateModuleData *ev =
						static_cast<RA3EvaAnnounceSpecialPowerReadyClientUpdateModuleData *>(md);
					if (!src.owner.empty()) ev->m_owner = src.owner.c_str();
					if (!src.ally.empty()) ev->m_ally = src.ally.c_str();
					if (!src.enemy.empty()) ev->m_enemy = src.enemy.c_str();
					if (!src.specialPowerName.empty())
						ev->m_specialPower = findRA3SpecialPowerForBind(src.specialPowerName);
					ev->m_justMonitorPercentReady = src.justMonitorPercentReady ? TRUE : FALSE;
					ev->m_checkPlayerPowerVisibility = src.checkPlayerPowerVisibility ? TRUE : FALSE;
				}
				else
				{
					RA3EvaAnnounceClientCreateModuleData *ev = static_cast<RA3EvaAnnounceClientCreateModuleData *>(md);
					if (!src.owner.empty()) ev->m_owner = src.owner.c_str();
					if (!src.ally.empty()) ev->m_ally = src.ally.c_str();
					if (!src.enemy.empty()) ev->m_enemy = src.enemy.c_str();
					ev->m_delay = src.delayFrames;
					ev->m_onlyIfVisible = src.onlyIfVisible ? TRUE : FALSE;
					ev->m_countAsFirstSighted = src.countAsFirstSighted ? TRUE : FALSE;
					ev->m_useObjectsPosition = src.useObjectsPosition ? TRUE : FALSE;
				}
				break;
			}
			case Sage::BinaryModuleSpec::MOD_AI_UPDATE:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				bindAIUpdateData(*static_cast<const Sage::BinaryAIUpdateSpec *>(ms.ext.get()), md);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_CONSTRUCTION_QUEUE:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				CC3ConstructionQueueModuleData *cq = static_cast<CC3ConstructionQueueModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinaryConstructionQueueSpec *>(ms.ext.get());
				assignAsciiVec(src.queues, cq->m_queues);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_STRUCTURE_UNPACK:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				RA3StructureUnpackUpdateModuleData *su = static_cast<RA3StructureUnpackUpdateModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinaryStructureUnpackSpec *>(ms.ext.get());
				su->m_unpackTime = msToFramesDuration(src.unpackTimeMs);
				if (src.hasUnpackTimeR4)
					su->m_unpackTimeR4 = msToFramesDuration(src.unpackTimeR4Ms);
				if (src.hasOffsetHeightAboveWater)
					su->m_offsetHeightAboveWater = iniQuantizeNum(src.offsetHeightAboveWater);
				if (!src.unpackCompleteSound.empty())
					su->m_unpackCompleteSound = src.unpackCompleteSound.c_str();
				break;
			}
			case Sage::BinaryModuleSpec::MOD_STRUCTURE_SELL:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				RA3StructureSellUpdateModuleData *ss = static_cast<RA3StructureSellUpdateModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinaryStructureSellSpec *>(ms.ext.get());
				ss->m_sellTime = msToFramesDuration(src.sellTimeMs);
				if (src.hasSellTimeR4)
					ss->m_sellTimeR4 = msToFramesDuration(src.sellTimeR4Ms);
				if (!src.activeCondition.empty())
					ss->m_activeCondition = src.activeCondition.c_str();
				break;
			}
			case Sage::BinaryModuleSpec::MOD_PRODUCTION_UPDATE:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				const auto &src = *static_cast<const Sage::BinaryProductionUpdateSpec *>(ms.ext.get());
				if (ms.className == "RA3ProductionUpdate")
				{
					RA3ProductionUpdateModuleData *pu = static_cast<RA3ProductionUpdateModuleData *>(md);
					pu->m_maxQueueEntries = src.maxQueueEntries;
					if (!src.queueType.empty())
						pu->m_queueType = src.queueType.c_str();
					pu->m_isConstructionYard = src.constructionYard ? TRUE : FALSE;
					if (src.hasNumDoorAnimations)
						pu->m_numDoorAnimations = src.numDoorAnimations;
					pu->m_doorOpeningTime = msToFramesDuration(src.doorOpeningTimeMs);
					pu->m_doorWaitOpenTime = msToFramesDuration(src.doorWaitOpenTimeMs);
					pu->m_doorClosingTime = msToFramesDuration(src.doorCloseTimeMs);
					pu->m_doorOpeningTimeMetaUnit = msToFramesDuration(src.doorOpeningTimeMetaUnitMs);
					if (src.hasDoorTimesR4)
					{
						pu->m_doorTimesR4 = TRUE;
						pu->m_doorOpeningTimeR4 = msToFramesDuration(src.doorOpeningTimeR4Ms);
						pu->m_doorWaitOpenTimeR4 = msToFramesDuration(src.doorWaitOpenTimeR4Ms);
						pu->m_doorClosingTimeR4 = msToFramesDuration(src.doorCloseTimeR4Ms);
						pu->m_doorOpeningTimeMetaUnitR4 = msToFramesDuration(src.doorOpeningTimeMetaUnitR4Ms);
					}
					pu->m_giveNoXP = src.ra3GiveNoXP ? TRUE : FALSE;
					for (const auto &gu : src.ra3GiveUpgrades)
						pu->m_giveUpgrades.push_back(std::make_pair(AsciiString(gu.first.c_str()), AsciiString(gu.second.c_str())));
					if (src.hasRA3NewObjectFadeInTime)
						pu->m_newObjectFadeInFrames = msToFramesDuration(src.ra3NewObjectFadeInTimeMs);
				}
				else
				{
					ProductionUpdateModuleData *pu = static_cast<ProductionUpdateModuleData *>(md);
					pu->m_maxQueueEntries = src.maxQueueEntries;
					if (src.hasNumDoorAnimations)
						pu->m_numDoorAnimations = src.numDoorAnimations;
					pu->m_doorOpeningTime = msToFramesDuration(src.doorOpeningTimeMs);
					pu->m_doorWaitOpenTime = msToFramesDuration(src.doorWaitOpenTimeMs);
					pu->m_doorClosingTime = msToFramesDuration(src.doorCloseTimeMs);
				}
				break;
			}
			case Sage::BinaryModuleSpec::MOD_QUEUE_EXIT:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				const auto &src = *static_cast<const Sage::BinaryQueueExitSpec *>(ms.ext.get());
				if (ms.className == "RA3QueueProductionExitUpdate")
				{
					RA3QueueProductionExitUpdateModuleData *qe = static_cast<RA3QueueProductionExitUpdateModuleData *>(md);
					qe->m_unitCreatePoint.x = iniQuantizeNum(src.createX);
					qe->m_unitCreatePoint.y = iniQuantizeNum(src.createY);
					qe->m_unitCreatePoint.z = iniQuantizeNum(src.createZ);
					qe->m_naturalRallyPoint.x = iniQuantizeNum(src.rallyX);
					qe->m_naturalRallyPoint.y = iniQuantizeNum(src.rallyY);
					qe->m_naturalRallyPoint.z = iniQuantizeNum(src.rallyZ);
					if (src.hasExitDelay)
						qe->m_exitDelayData = msToFramesDuration(src.exitDelayMs);
					if (src.hasExitDelayR4)
						qe->m_exitDelayR4 = msToFramesDuration(src.exitDelayR4Ms);
					qe->m_allowAirborneCreationData = src.allowAirborneCreation ? TRUE : FALSE;
					qe->m_initialBurst = src.initialBurst;
					qe->m_placementViewAngle = iniQuantizeNum(src.placementViewAngleDeg) * PI / 180.0f;
				}
				else
				{
					QueueProductionExitUpdateModuleData *qe = static_cast<QueueProductionExitUpdateModuleData *>(md);
					qe->m_unitCreatePoint.x = iniQuantizeNum(src.createX);
					qe->m_unitCreatePoint.y = iniQuantizeNum(src.createY);
					qe->m_unitCreatePoint.z = iniQuantizeNum(src.createZ);
					qe->m_naturalRallyPoint.x = iniQuantizeNum(src.rallyX);
					qe->m_naturalRallyPoint.y = iniQuantizeNum(src.rallyY);
					qe->m_naturalRallyPoint.z = iniQuantizeNum(src.rallyZ);
					if (src.hasExitDelay)
						qe->m_exitDelayData = msToFramesDuration(src.exitDelayMs);
					qe->m_allowAirborneCreationData = src.allowAirborneCreation ? TRUE : FALSE;
					qe->m_initialBurst = src.initialBurst;
				}
				break;
			}
			case Sage::BinaryModuleSpec::MOD_PARKING_PLACE:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				const auto &src = *static_cast<const Sage::BinaryParkingPlaceSpec *>(ms.ext.get());
				if (ms.className == "RA3ParkingPlaceBehavior")
				{
					RA3ParkingPlaceBehaviorModuleData *pp = static_cast<RA3ParkingPlaceBehaviorModuleData *>(md);
					pp->m_numRows = src.numRows;
					pp->m_numCols = src.numCols;
					pp->m_approachHeight = iniQuantizeNum(src.approachHeight);
					pp->m_hasRunways = src.hasRunways ? TRUE : FALSE;
					pp->m_parkInHangars = src.parkInHangars ? TRUE : FALSE;
					pp->m_bones = src.ra3Bones ? TRUE : FALSE;
					if (!src.ra3HelipadBone.empty())
						pp->m_helipadBone = src.ra3HelipadBone.c_str();
					pp->m_limitedSpots = src.ra3LimitedSpots;
					if (src.hasRA3QueueDistance)
						pp->m_queueDistance = iniQuantizeNum(src.ra3QueueDistance);
					if (src.hasRA3ProducedAboveHeight)
						pp->m_producedAboveHeight = iniQuantizeNum(src.ra3ProducedAboveHeight);
					if (src.hasRA3DoorsUnpackOpen)
						pp->m_doorsUnpackOpen = src.ra3DoorsUnpackOpen ? TRUE : FALSE;
					if (src.hasRA3DoorOpenTime)
						pp->m_doorOpenFrames = msToFramesDuration(src.ra3DoorOpenTimeMs);
					if (src.hasRA3DoorCloseTime)
						pp->m_doorCloseFrames = msToFramesDuration(src.ra3DoorCloseTimeMs);
					if (!src.ra3CanParkFilter.empty())
						pp->m_canParkFilter.parseString(src.ra3CanParkFilter.c_str());
				}
				else
				{
					ParkingPlaceBehaviorModuleData *pp = static_cast<ParkingPlaceBehaviorModuleData *>(md);
					pp->m_numRows = src.numRows;
					pp->m_numCols = src.numCols;
					pp->m_approachHeight = iniQuantizeNum(src.approachHeight);
					pp->m_hasRunways = src.hasRunways ? TRUE : FALSE;
					pp->m_parkInHangars = src.parkInHangars ? TRUE : FALSE;
				}
				break;
			}
			case Sage::BinaryModuleSpec::MOD_DOCK_UPDATE:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				const auto &src = *static_cast<const Sage::BinaryDockUpdateSpec *>(ms.ext.get());
				if (src.ra3Kind == 2)
				{
					RA3OreNodeBehaviorModuleData *on = static_cast<RA3OreNodeBehaviorModuleData *>(md);
					if (src.hasStartingBoxes) on->m_startingBoxesData = src.startingBoxes;
					on->m_deliveryAmount = src.ra3DeliveryAmount;
					on->m_deliveryAmountWhenEmpty = src.ra3DeliveryAmountWhenEmpty;
					if (src.hasRA3CashMultiplier) on->m_cashMultiplier = iniQuantizeNum(src.ra3CashMultiplierPct) / 100.0f;
					if (src.hasRA3ActionTime) on->m_actionTime = msToFramesDuration(src.ra3ActionTimeMs);
					if (src.hasRA3DeliveryTime) on->m_deliveryTime = msToFramesDuration(src.ra3DeliveryTimeMs);
					if (src.hasRA3MoveToExtractTime) on->m_moveToExtractTime = msToFramesDuration(src.ra3MoveToExtractTimeMs);
					if (src.hasRA3ExtractTime) on->m_extractTime = msToFramesDuration(src.ra3ExtractTimeMs);
					if (src.hasRA3MoveToDeliverTime) on->m_moveToDeliverTime = msToFramesDuration(src.ra3MoveToDeliverTimeMs);
					if (!src.ra3DeliveryCondition.empty())
					{
						const Int bit = ModelConditionFlags::getSingleBitFromName(src.ra3DeliveryCondition.c_str());
						if (bit >= 0) on->m_deliveryCondition = (ModelConditionFlagType)bit;
					}
					if (!src.ra3ReturnCondition.empty())
					{
						const Int bit = ModelConditionFlags::getSingleBitFromName(src.ra3ReturnCondition.c_str());
						if (bit >= 0) on->m_returnCondition = (ModelConditionFlagType)bit;
					}
					if (!src.ra3ExtractCondition.empty())
					{
						const Int bit = ModelConditionFlags::getSingleBitFromName(src.ra3ExtractCondition.c_str());
						if (bit >= 0) on->m_extractCondition = (ModelConditionFlagType)bit;
					}
					if (!src.ra3MoveBackCondition.empty())
					{
						const Int bit = ModelConditionFlags::getSingleBitFromName(src.ra3MoveBackCondition.c_str());
						if (bit >= 0) on->m_moveBackCondition = (ModelConditionFlagType)bit;
					}
					on->m_maxGatheredValue = src.ra3MaxGatheredValue;
					if (src.hasRA3LowNotificationPercent)
						on->m_lowNotificationPercent = iniQuantizeNum(src.ra3LowNotificationPct) / 100.0f;
					if (!src.ra3LowNotificationEva.empty()) on->m_lowNotificationEva = src.ra3LowNotificationEva.c_str();
					if (!src.ra3DepletedNotificationEva.empty()) on->m_depletedNotificationEva = src.ra3DepletedNotificationEva.c_str();
					if (!src.ra3DepletedAudio.empty()) on->m_depletedAudio = src.ra3DepletedAudio.c_str();
					break;
				}
				if (src.ra3Kind == 3)
				{
					RA3AssistedPlacementBehaviorModuleData *ap = static_cast<RA3AssistedPlacementBehaviorModuleData *>(md);
					ap->m_placementHintFlags = src.ra3PlacementHintFlags;
					if (src.hasRA3SnappingDistance) ap->m_snappingDistance = iniQuantizeNum(src.ra3SnappingDistance);
					if (!src.ra3PlacementRequirement.empty()) ap->m_requirementFilter = src.ra3PlacementRequirement.c_str();
					break;
				}
				if (src.ra3Kind == 4)
				{
					RA3AssistedPlacementInfoBehaviorModuleData *info = static_cast<RA3AssistedPlacementInfoBehaviorModuleData *>(md);
					if (src.hasRA3PlacementOffset)
					{
						info->m_suggestedOffset.x = iniQuantizeNum(src.ra3OffsetX);
						info->m_suggestedOffset.y = iniQuantizeNum(src.ra3OffsetY);
						info->m_suggestedOffset.z = iniQuantizeNum(src.ra3OffsetZ);
					}
					if (src.hasRA3PlacementAllowShrouded)
						info->m_allowShrouded = src.ra3PlacementAllowShrouded ? TRUE : FALSE;
					if (src.hasRA3Restriction)
					{
						info->m_restriction.set = TRUE;
						info->m_restriction.radius = iniQuantizeNum(src.ra3RestrictionRadius);
						if (!src.ra3RestrictionFilter.empty())
							info->m_restriction.filter = src.ra3RestrictionFilter.c_str();
					}
					for (const auto &hs : src.ra3PlacementHints)
					{
						RA3AssistedPlacementInfoBehaviorModuleData::HintObject h;
						h.displayObject = hs.displayObject.c_str();
						h.opacity = iniQuantizeNum(hs.opacity);
						h.shaders = hs.shaders ? TRUE : FALSE;
						if (!hs.playerTemplate.empty()) h.playerTemplate = hs.playerTemplate.c_str();
						if (!hs.filter.empty()) h.filter = hs.filter.c_str();
						info->m_hints.push_back(std::move(h));
					}
					break;
				}
				if (src.ra3Kind == 5)
				{
					RA3OreMinerBehaviorModuleData *om = static_cast<RA3OreMinerBehaviorModuleData *>(md);
					om->m_deliveryCapacity = src.ra3DeliveryAmount;
					if (src.hasRA3DeliveryTime)
						om->m_deliveryTime = msToFramesDuration(src.ra3DeliveryTimeMs);
					for (const std::string &fs : src.oreMinerForbiddenStatus)
						om->m_forbiddenStatus.push_back(AsciiString(fs.c_str()));
					break;
				}
				if (src.ra3Kind == 1)
				{
					RA3QueueDockBehaviorModuleData *qd = static_cast<RA3QueueDockBehaviorModuleData *>(md);
					if (src.hasNumberApproachPositions)
						qd->m_numberApproachPositionsData = src.numberApproachPositions;
					if (src.hasAllowsPassthrough)
						qd->m_isAllowPassthrough = src.allowsPassthrough ? TRUE : FALSE;
					if (!src.approachBonePrefix.empty())
						qd->m_queueBonePrefix = src.approachBonePrefix.c_str();
					if (!src.ra3TurnTableBone.empty())
						qd->m_turnTableBone = src.ra3TurnTableBone.c_str();
					if (!src.ra3DockStartBone.empty())
						qd->m_dockStartBone = src.ra3DockStartBone.c_str();
					if (!src.ra3DockActionBone.empty())
						qd->m_dockActionBone = src.ra3DockActionBone.c_str();
					if (!src.ra3DockEndBone.empty())
						qd->m_dockEndBone = src.ra3DockEndBone.c_str();
					if (!src.ra3DockingCondition.empty())
					{
						const Int bit = ModelConditionFlags::getSingleBitFromName(src.ra3DockingCondition.c_str());
						if (bit >= 0)
							qd->m_dockingCondition = (ModelConditionFlagType)bit;
					}
					break;
				}
				if (src.ra3Kind == 6)
				{
					CC3SupplyCenterDockUpdateModuleData *cd = static_cast<CC3SupplyCenterDockUpdateModuleData *>(md);
					if (src.hasNumberApproachPositions)
						cd->m_numberApproachPositions = src.numberApproachPositions;
					if (src.hasAllowsPassthrough)
						cd->m_allowsPassthrough = src.allowsPassthrough ? TRUE : FALSE;
					if (src.hasCC3DockMinTimeSec)
						cd->m_minDockTime = iniQuantizeNum(src.cc3DockMinTimeSec);
					if (src.hasCC3ObjectsInLineWeight)
						cd->m_objectsInLineWeight = iniQuantizeNum(src.cc3ObjectsInLineWeightSec);
					if (src.hasCC3ValueMultiplier)
						cd->m_valueMultiplier = iniQuantizeNum(src.cc3ValueMultiplier);
					cd->m_distributedDeposit = src.cc3DistributedDeposit ? TRUE : FALSE;
					break;
				}
				DockUpdateModuleData *dk = static_cast<DockUpdateModuleData *>(md);
				if (src.hasNumberApproachPositions)
					dk->m_numberApproachPositionsData = src.numberApproachPositions;
				if (src.hasAllowsPassthrough)
					dk->m_isAllowPassthrough = src.allowsPassthrough ? TRUE : FALSE;
				if (!src.approachBonePrefix.empty())
					dk->m_approachBonePrefix = src.approachBonePrefix.c_str();
				if (!src.isWarehouse)
				{
					SupplyCenterDockUpdateModuleData *sc = static_cast<SupplyCenterDockUpdateModuleData *>(md);
					if (src.hasGrantTemporaryStealth)
						sc->m_grantTemporaryStealthFrames = msToFramesDuration(src.grantTemporaryStealthMs);
					if (src.hasCC3MinDockTime)
						sc->m_cc3MinDockTime = msToFramesDuration(src.cc3MinDockTimeMs);
				}
				else
				{
					SupplyWarehouseDockUpdateModuleData *sw = static_cast<SupplyWarehouseDockUpdateModuleData *>(md);
					if (src.hasStartingBoxes)
						sw->m_startingBoxesData = src.startingBoxes;
					sw->m_deleteWhenEmpty = src.deleteWhenEmpty ? TRUE : FALSE;
					sw->m_cc3BoxValue = src.ra3DeliveryAmount;
				}
				break;
			}
			case Sage::BinaryModuleSpec::MOD_AUTO_DEPOSIT:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				const auto &src = *static_cast<const Sage::BinaryAutoDepositSpec *>(ms.ext.get());
				if (ms.className == "RA3AutoDepositUpdate")
				{
					RA3AutoDepositUpdateModuleData *ad = static_cast<RA3AutoDepositUpdateModuleData *>(md);
					ad->m_depositFrame = msToFramesDuration(src.depositTimingMs);
					if (src.hasRA3DepositTimingR4)
					{
						ad->m_hasDepositFrameR4 = TRUE;
						ad->m_depositFrameR4 = msToFramesDuration(src.ra3DepositTimingR4Ms);
					}
					ad->m_depositAmount = src.depositAmount;
					ad->m_initialCaptureBonus = src.initialCaptureBonus;
					ad->m_isActualMoney = src.actualMoney ? TRUE : FALSE;
					ad->m_giveNoXP = src.ra3GiveNoXP ? TRUE : FALSE;
					ad->m_onlyWhenGarrisoned = src.ra3OnlyWhenGarrisoned ? TRUE : FALSE;
					ad->m_activeWhenRepairing = src.ra3ActiveWhenRepairing ? TRUE : FALSE;
				}
				else
				{
					AutoDepositUpdateModuleData *ad = static_cast<AutoDepositUpdateModuleData *>(md);
					ad->m_depositFrame = msToFramesDuration(src.depositTimingMs);
					ad->m_depositAmount = src.depositAmount;
					ad->m_initialCaptureBonus = src.initialCaptureBonus;
					ad->m_isActualMoney = src.actualMoney ? TRUE : FALSE;
				}
				break;
			}
			case Sage::BinaryModuleSpec::MOD_ATTR_MOD_POOL:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				RA3AttributeModifierPoolModuleData *amp = static_cast<RA3AttributeModifierPoolModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinaryAttrModPoolSpec *>(ms.ext.get());
				for (const auto &lm : src.levelModifiers)
				{
					RA3AttributeModifierPoolModuleData::LevelThing lt;
					lt.level = lm.first;
					lt.name = lm.second.c_str();
					amp->m_levelModifiers.push_back(lt);
				}
				for (const auto &lu : src.levelUpgrades)
				{
					RA3AttributeModifierPoolModuleData::LevelThing lt;
					lt.level = lu.first;
					lt.name = lu.second.c_str();
					amp->m_levelUpgrades.push_back(lt);
				}
				break;
			}
			case Sage::BinaryModuleSpec::MOD_WEAPON_STATUSES:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				const auto &src = *static_cast<const Sage::BinaryWeaponStatusesSpec *>(ms.ext.get());
				static const char *const kMonitorOptionNames[] = { "MASTER", "KILL_WHEN_RELEASED", "RELEASE_WHEN_MASTER_CHANGES_TARGET", nullptr };
				if (ms.className == "RA3ChargeWeaponUpdate")
				{
					RA3ChargeWeaponUpdateModuleData *d = static_cast<RA3ChargeWeaponUpdateModuleData *>(md);
					d->m_chargeFrames = src.ra3ChargeFrames;
					d->m_overChargeFrames = src.ra3OverChargeFrames;
					d->m_overChargePercent = iniQuantizeNum(src.ra3OverChargePercent);
					assignAsciiVec(src.ra3ChargeRequired, d->m_requiredStatus);
					assignAsciiVec(src.ra3ChargeForbidden, d->m_forbiddenStatus);
				}
				else if (ms.className == "RA3NotifyWhenAttackingBehavior")
				{
					RA3NotifyWhenAttackingBehaviorModuleData *d = static_cast<RA3NotifyWhenAttackingBehaviorModuleData *>(md);
					d->m_notifyRadius = iniQuantizeNum(src.ra3NotifyRadius);
					d->m_notifyMax = src.ra3NotifyMax;
					d->m_notifySlotType = src.ra3NotifySlotType;
					d->m_notifyMobile = src.ra3NotifyMobile ? TRUE : FALSE;
					d->m_notifyIgnoreDisabled = src.ra3NotifyIgnoreDisabled ? TRUE : FALSE;
					assignAsciiVec(src.ra3NotifyFriends, d->m_notifyFriends);
					if (!src.ra3NotifyFilter.empty())
						d->m_notifyFilter.parseString(src.ra3NotifyFilter.c_str());
					if (!src.ra3NotifyAssistModuleId.empty())
						d->m_assistModuleId = src.ra3NotifyAssistModuleId.c_str();
				}
				else if (ms.className == "RA3AttackAssistResponseBehavior")
				{
					RA3AttackAssistResponseBehaviorModuleData *d = static_cast<RA3AttackAssistResponseBehaviorModuleData *>(md);
					assignAsciiVec(src.ra3AssistStatus, d->m_assistStatus);
					d->m_assistSlotType = src.ra3AssistSlotType;
				}
				else if (ms.className == "RA3InvalidTargetsDeathUpdate")
				{
					RA3InvalidTargetsDeathUpdateModuleData *d = static_cast<RA3InvalidTargetsDeathUpdateModuleData *>(md);
					assignAsciiVec(src.ra3InvalidStatus, d->m_invalidStatus);
				}
				else if (ms.className == "RA3OCLMonitorUpdate")
				{
					RA3OCLMonitorUpdateModuleData *d = static_cast<RA3OCLMonitorUpdateModuleData *>(md);
					if (!src.ra3MonitorOptionNames.empty())
					{
						UnsignedInt opts = 0;
						for (const std::string &on : src.ra3MonitorOptionNames)
						{
							const int idx = indexInList(on.c_str(), kMonitorOptionNames);
							if (idx >= 0)
								opts |= (1u << idx);
						}
						d->m_options = opts;
					}
					assignAsciiVec(src.ra3MonitorRequired, d->m_requiredMasterStatus);
				}
				else if (ms.className == "RA3HitReactionBehavior")
				{
					RA3HitReactionBehaviorModuleData *d = static_cast<RA3HitReactionBehaviorModuleData *>(md);
					d->m_lightFrames = src.ra3HitLightFrames;
					d->m_mediumFrames = src.ra3HitMediumFrames;
					d->m_heavyFrames = src.ra3HitHeavyFrames;
					d->m_lightThreshold = iniQuantizeNum(src.ra3HitLight);
					d->m_mediumThreshold = iniQuantizeNum(src.ra3HitMedium);
					d->m_heavyThreshold = iniQuantizeNum(src.ra3HitHeavy);
					if (src.hasRA3HitDeaths)
						d->m_deathTypes = parseDeathTypeFlagsSpec(src.ra3HitDeathTypesSpec);
					assignAsciiVec(src.ra3HitRequired, d->m_requiredStatus);
					assignAsciiVec(src.ra3HitForbidden, d->m_forbiddenStatus);
					d->m_rotateToSource = src.ra3HitRotate ? TRUE : FALSE;
					d->m_ignoreIdleCheck = src.ra3HitIgnoreIdle ? TRUE : FALSE;
					d->m_goIdleWhenDamaged = src.ra3HitGoIdle ? TRUE : FALSE;
				}
				else if (ms.className == "RA3AimWeaponBehavior")
				{
					RA3AimWeaponBehaviorModuleData *d = static_cast<RA3AimWeaponBehaviorModuleData *>(md);
					d->m_aimLowThreshold = iniQuantizeNum(src.ra3AimLow);
					d->m_aimHighThreshold = iniQuantizeNum(src.ra3AimHigh);
					d->m_aimNearDistance = iniQuantizeNum(src.ra3AimNear);
					d->m_aimFarDistance = iniQuantizeNum(src.ra3AimFar);
				}
				else if (ms.className == "RA3EmotionTrackerUpdate")
				{
					RA3EmotionTrackerUpdateModuleData *d = static_cast<RA3EmotionTrackerUpdateModuleData *>(md);
					assignAsciiVec(src.ra3Emotions, d->m_emotions);
				}
				break;
			}
			case Sage::BinaryModuleSpec::MOD_STANCES:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				RA3StancesBehaviorModuleData *st = static_cast<RA3StancesBehaviorModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinaryStancesSpec *>(ms.ext.get());
				assignAsciiVec(src.stances, st->m_stances);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_UPGRADE_FAMILY:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				bindUpgradeFamilyData(*static_cast<const Sage::BinaryUpgradeModuleSpec *>(ms.ext.get()), ms.className, md);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_CREATE_OBJECT_DIE:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				const auto &src = *static_cast<const Sage::BinaryCreateObjectDieSpec *>(ms.ext.get());
				if (ms.className == "RA3CreateObjectDie")
				{
					RA3CreateObjectDieModuleData *cd = static_cast<RA3CreateObjectDieModuleData *>(md);
					if (!src.creationListName.empty() && TheRA3ObjectCreationListStore)
						cd->m_ocl = TheRA3ObjectCreationListStore->findObjectCreationList(src.creationListName.c_str());
					cd->m_transferPreviousHealth = src.transferPreviousHealth ? TRUE : FALSE;
					cd->m_transferSelection = src.transferSelection ? TRUE : FALSE;
					bindRA3DieMuxData(src.dieMux, cd->m_dieMuxData);
				}
				else
				{
					CreateObjectDieModuleData *cd = static_cast<CreateObjectDieModuleData *>(md);
					if (!src.creationListName.empty() && TheObjectCreationListStore)
						cd->m_ocl = TheObjectCreationListStore->findObjectCreationList(src.creationListName.c_str());
					cd->m_transferPreviousHealth = src.transferPreviousHealth ? TRUE : FALSE;
					cd->m_transferSelection = src.transferSelection ? TRUE : FALSE;
					bindZHDieMuxData(src.dieMux, cd->m_dieMuxData);
				}
				break;
			}
			case Sage::BinaryModuleSpec::MOD_AUTO_HEAL:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				const auto &src = *static_cast<const Sage::BinaryAutoHealSpec *>(ms.ext.get());
				if (ms.className == "RA3AutoHealBehavior")
				{
					RA3AutoHealBehaviorModuleData *ah = static_cast<RA3AutoHealBehaviorModuleData *>(md);
					bindRA3UpgradeMuxData(src.mux, ah->m_upgradeMuxData);
					ah->m_initiallyActive = src.startsActive ? TRUE : FALSE;
					ah->m_singleBurst = src.singleBurst ? TRUE : FALSE;
					ah->m_healingAmount = src.healingAmount;
					if (src.hasHealingDelay)
						ah->m_healingDelay = msToFramesDuration(src.healingDelayMs);
					if (src.hasStartHealingDelay)
						ah->m_startHealingDelay = msToFramesDuration(src.startHealingDelayMs);
					ah->m_radius = iniQuantizeNum(src.radius);
					ah->m_affectsWholePlayer = src.affectsWholePlayer ? TRUE : FALSE;
					ah->m_skipSelfForHealing = src.skipSelfForHealing ? TRUE : FALSE;
					ah->m_healOnlyIfNotUnderAttack = src.healOnlyIfNotUnderAttack ? TRUE : FALSE;
					ah->m_healOnlyIfNotInCombat = src.healOnlyIfNotInCombat ? TRUE : FALSE;
					for (const std::string &rs : src.ra3RequiredStatus)
						ah->m_ra3RequiredStatus.push_back(AsciiString(rs.c_str()));
					ah->m_ra3ModuleId = src.ra3ModuleId.c_str();
					if (src.hasHealingDelayR4)
						ah->m_healingDelayR4 = msToFramesDuration(src.healingDelayR4Ms);
					if (src.hasStartHealingDelayR4)
						ah->m_startHealingDelayR4 = msToFramesDuration(src.startHealingDelayR4Ms);
					if (!src.kindOf.empty())
						bindKindOfMask(src.kindOf, ah->m_kindOf);
					if (!src.forbiddenKindOf.empty())
						bindKindOfMask(src.forbiddenKindOf, ah->m_forbiddenKindOf);
				}
				else
				{
					AutoHealBehaviorModuleData *ah = static_cast<AutoHealBehaviorModuleData *>(md);
					bindZHUpgradeMuxData(src.mux, ah->m_upgradeMuxData);
					ah->m_initiallyActive = src.startsActive ? TRUE : FALSE;
					ah->m_singleBurst = src.singleBurst ? TRUE : FALSE;
					ah->m_healingAmount = src.healingAmount;
					if (src.hasHealingDelay)
						ah->m_healingDelay = msToFramesDuration(src.healingDelayMs);
					if (src.hasStartHealingDelay)
						ah->m_startHealingDelay = msToFramesDuration(src.startHealingDelayMs);
					ah->m_radius = iniQuantizeNum(src.radius);
					ah->m_affectsWholePlayer = src.affectsWholePlayer ? TRUE : FALSE;
					ah->m_skipSelfForHealing = src.skipSelfForHealing ? TRUE : FALSE;
					if (!src.kindOf.empty())
						bindKindOfMask(src.kindOf, ah->m_kindOf);
					if (!src.forbiddenKindOf.empty())
						bindKindOfMask(src.forbiddenKindOf, ah->m_forbiddenKindOf);
				}
				break;
			}
			case Sage::BinaryModuleSpec::MOD_SPAWN_BEHAVIOR:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				const auto &src = *static_cast<const Sage::BinarySpawnBehaviorSpec *>(ms.ext.get());
				if (ms.className == "RA3SpawnBehavior")
				{
					RA3SpawnBehaviorModuleData *sb = static_cast<RA3SpawnBehaviorModuleData *>(md);
					sb->m_spawnNumberData = src.spawnNumber;
					sb->m_spawnReplaceDelayData = (Int)msToFramesDuration(src.spawnReplaceDelayMs);
					sb->m_initialBurst = src.initialBurst;
					sb->m_isOneShotData = src.oneShot ? TRUE : FALSE;
					sb->m_canReclaimOrphans = src.canReclaimOrphans ? TRUE : FALSE;
					sb->m_aggregateHealth = src.aggregateHealth ? TRUE : FALSE;
					sb->m_exitByBudding = src.exitByBudding ? TRUE : FALSE;
					sb->m_spawnedRequireSpawner = src.spawnedRequireSpawner ? TRUE : FALSE;
					sb->m_spawnInsideBuilding = src.ra3SpawnInsideBuilding ? TRUE : FALSE;
					sb->m_spawnOnUnpack = src.ra3SpawnOnUnpack ? TRUE : FALSE;
					sb->m_killOnDisabled = src.ra3KillOnDisabled ? TRUE : FALSE;
					sb->m_killOnCaptured = src.ra3KillOnCaptured ? TRUE : FALSE;
					sb->m_killWhenInvalid = src.ra3KillWhenInvalid ? TRUE : FALSE;
					for (const std::string &rs : src.ra3RequiredStatus)
						sb->m_requiredStatus.push_back(AsciiString(rs.c_str()));
					for (const std::string &fs : src.ra3ForbiddenStatus)
						sb->m_forbiddenStatus.push_back(AsciiString(fs.c_str()));
					sb->m_setPurchasePrice = src.ra3SetPurchasePrice ? TRUE : FALSE;
					if (src.hasRA3FadeInTime)
						sb->m_fadeInFrames = msToFramesDuration(src.ra3FadeInTimeMs);
					sb->m_slavesHaveFreeWill = src.slavesHaveFreeWill ? TRUE : FALSE;
					sb->m_combineOnCreate = src.combineOnCreate ? TRUE : FALSE;
					sb->m_passExperienceToSpawned = src.passExperienceToSpawned ? TRUE : FALSE;
					for (const std::string &tn : src.spawnTemplateNames)
						sb->m_spawnTemplateNameData.push_back(AsciiString(tn.c_str()));
					if (src.hasDieMux)
						bindRA3DieMuxData(src.dieMux, sb->m_dieMuxData);
				}
				else
				{
					SpawnBehaviorModuleData *sb = static_cast<SpawnBehaviorModuleData *>(md);
					sb->m_spawnNumberData = src.spawnNumber;
					sb->m_spawnReplaceDelayData = (Int)msToFramesDuration(src.spawnReplaceDelayMs);
					sb->m_initialBurst = src.initialBurst;
					sb->m_isOneShotData = src.oneShot ? TRUE : FALSE;
					sb->m_canReclaimOrphans = src.canReclaimOrphans ? TRUE : FALSE;
					sb->m_aggregateHealth = src.aggregateHealth ? TRUE : FALSE;
					sb->m_exitByBudding = src.exitByBudding ? TRUE : FALSE;
					sb->m_spawnedRequireSpawner = src.spawnedRequireSpawner ? TRUE : FALSE;
					sb->m_slavesHaveFreeWill = src.slavesHaveFreeWill ? TRUE : FALSE;
					for (const std::string &tn : src.spawnTemplateNames)
						sb->m_spawnTemplateNameData.push_back(AsciiString(tn.c_str()));
					if (src.hasDieMux)
						bindZHDieMuxData(src.dieMux, sb->m_dieMuxData);
				}
				break;
			}
			case Sage::BinaryModuleSpec::MOD_CHRONO_POWER:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				const auto &src = *static_cast<const Sage::BinaryChronoPowerSpec *>(ms.ext.get());
				static const char *const kTelefragNames[] = { "NONE", "HEALTH_SUBTRACTION", "INSTANT_DEATH_TELEPORTER_ONLY", "SWAP", nullptr };
				if (src.chronoKind == Sage::BinaryChronoPowerSpec::CHR_RA3_STORE)
				{
					RA3StoreObjectsSpecialPowerModuleData *st = static_cast<RA3StoreObjectsSpecialPowerModuleData *>(md);
					bindRA3SpecialPowerBaseData(src.base, st);
					st->m_linkID = src.linkID;
					st->m_radius = iniQuantizeNum(src.radius);
					if (!src.filter.empty())
						st->m_filter.parseString(src.filter.c_str());
					if (!src.oclName.empty() && TheRA3ObjectCreationListStore)
						st->m_ocl = TheRA3ObjectCreationListStore->findObjectCreationList(src.oclName.c_str());
					if (!src.ra3TargetMarker.empty())
						st->m_targetMarker = src.ra3TargetMarker.c_str();
					if (!src.ra3InitiateFX.empty() && TheSageFXListStore)
						st->m_initiateFX = TheSageFXListStore->findFXList(src.ra3InitiateFX.c_str());
					if (src.hasRiftDelay)
						st->m_riftDelay = msToFramesDuration(src.riftDelayMs);
					if (src.hasRiftDuration)
						st->m_riftDuration = msToFramesDuration(src.riftDurationMs);
					if (!src.ra3TeleportOCL.empty())
						st->m_legacyRiftBeaconOCL = src.ra3TeleportOCL.c_str();
					break;
				}
				if (src.chronoKind == Sage::BinaryChronoPowerSpec::CHR_RA3_TELEPORT)
				{
					RA3TeleportStoredObjectsSpecialPowerModuleData *tp = static_cast<RA3TeleportStoredObjectsSpecialPowerModuleData *>(md);
					bindRA3SpecialPowerBaseData(src.base, tp);
					tp->m_linkID = src.linkID;
					if (!src.filter.empty())
						tp->m_filter.parseString(src.filter.c_str());
					if (!src.oclName.empty() && TheRA3ObjectCreationListStore)
						tp->m_ocl = TheRA3ObjectCreationListStore->findObjectCreationList(src.oclName.c_str());
					if (!src.ra3TeleportOCL.empty())
						tp->m_teleportOCL = src.ra3TeleportOCL.c_str();
					if (!src.ra3InitiateFX.empty() && TheSageFXListStore)
						tp->m_initiateFX = TheSageFXListStore->findFXList(src.ra3InitiateFX.c_str());
					tp->m_riftTeleport = src.ra3RiftTeleport ? TRUE : FALSE;
					if (src.hasSwapDelay)
						tp->m_swapDelay = msToFramesDuration(src.swapDelayMs);
					break;
				}
				if (src.chronoKind == Sage::BinaryChronoPowerSpec::CHR_RA3_TELEPORT_UPDATE)
				{
					RA3TeleportStoredObjectsUpdateModuleData *tu = static_cast<RA3TeleportStoredObjectsUpdateModuleData *>(md);
					if (!src.base.specialPowerTemplate.empty())
						tu->m_specialPowerTemplate = findRA3SpecialPowerForBind(src.base.specialPowerTemplate);
					if (src.hasRA3InitialDelay)
						tu->m_ra3InitialDelay = iniQuantizeNum(src.ra3InitialDelay);
					tu->m_ra3DelayTime = iniQuantizeNum(src.ra3DelayTime);
					tu->m_ra3FadeInTime = iniQuantizeNum(src.ra3FadeInTime);
					tu->m_ra3FadeScale = iniQuantizeNum(src.ra3FadeScale);
					tu->m_ra3GetObjectsAtStore = src.ra3GetObjectsAtStore ? TRUE : FALSE;
					if (!src.telefrag.empty())
					{
						const int tf = indexInList(src.telefrag.c_str(), kTelefragNames);
						if (tf >= 0)
							tu->m_telefrag = tf;
					}
					if (!src.instaKillFilter.empty())
						tu->m_instaKill.parseString(src.instaKillFilter.c_str());
					if (!src.collidesWithFilter.empty())
						tu->m_collidesWith.parseString(src.collidesWithFilter.c_str());
					if (!src.ra3RiftShader.empty())
						tu->m_ra3RiftShader = src.ra3RiftShader.c_str();
					if (!src.ra3TriggerFX.empty() && TheSageFXListStore)
						tu->m_ra3TriggerFX = TheSageFXListStore->findFXList(src.ra3TriggerFX.c_str());
					if (!src.ra3TargetFX.empty() && TheSageFXListStore)
						tu->m_ra3TargetFX = TheSageFXListStore->findFXList(src.ra3TargetFX.c_str());
					break;
				}
				throw INI_INVALID_DATA;
			}
			case Sage::BinaryModuleSpec::MOD_TOGGLE_ABILITY:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				RA3ToggleAbilityUpdateModuleData *tg = static_cast<RA3ToggleAbilityUpdateModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinaryToggleAbilitySpec *>(ms.ext.get());
				if (!src.specialPowerTemplate.empty())
					tg->m_specialPowerTemplate = findRA3SpecialPowerForBind(src.specialPowerTemplate);
				for (const std::string &sl : src.stateLines)
				{
					RA3ToggleAbilityUpdateModuleData::State st;
					bindToggleStateLine(sl, st);
					tg->m_states.push_back(std::move(st));
				}
				if (!src.triggerModifier.empty())
					tg->m_triggerModifier = src.triggerModifier.c_str();
				if (src.hasUnpackTime)
					tg->setUnpackTime(src.unpackTimeMs, msToFramesDuration(src.unpackTimeMs));
				if (src.hasPackTime)
					tg->setPackTime(src.packTimeMs, msToFramesDuration(src.packTimeMs));
				tg->m_reconstitute = src.reconstitute ? TRUE : FALSE;
				tg->m_handOver = src.handOver ? TRUE : FALSE;
				tg->m_forceIdleAfterToggle = src.forceIdleAfterToggle ? TRUE : FALSE;
				if (src.hasRA3ReloadAll)
					tg->m_ra3ReloadAll = src.ra3ReloadAll ? TRUE : FALSE;
				if (src.hasRA3TriggerModFrames)
					tg->setModifierFrames(src.ra3TriggerModFrames);
				for (const std::string &re : src.ra3ReloadEntries)
					tg->m_ra3ReloadEntries.push_back(AsciiString(re.c_str()));
				if (!src.abilityOptionBits.empty())
					bindAbilityOptions(src.abilityOptionBits, tg->m_abilityOptions);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_SPECIAL_ABILITY_UPDATE:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				RA3SpecialAbilityUpdateModuleData *sa = static_cast<RA3SpecialAbilityUpdateModuleData *>(md);
				const auto &src = *static_cast<const Sage::BinarySpecialAbilityUpdateSpec *>(ms.ext.get());
				static const char *const kSwitchLocomotorNames[] = { "NONE", "FLY", "LAND", nullptr };
				static const struct { const char *name; UnsignedInt bit; } kReplaceOptions[] = {
					{ "CHECK_BUILD_ASSISTANT", RA3SpecialAbilityUpdateModuleData::REPLACE_CHECK_BUILD_ASSISTANT },
					{ "DISABLE_DURING_REPLACE", RA3SpecialAbilityUpdateModuleData::REPLACE_DISABLE_DURING_REPLACE },
					{ "COPY_UPGRADES", RA3SpecialAbilityUpdateModuleData::REPLACE_COPY_UPGRADES },
					{ "DISABLE_NEW_OBJECT_DURING_UNPACK", RA3SpecialAbilityUpdateModuleData::REPLACE_DISABLE_NEW_OBJECT_DURING_UNPACK },
					{ "IGNORE_TERRAIN_RESTRICTIONS", RA3SpecialAbilityUpdateModuleData::REPLACE_IGNORE_TERRAIN_RESTRICTIONS },
					{ "CLEAR_LOCATION", RA3SpecialAbilityUpdateModuleData::REPLACE_CLEAR_LOCATION },
					{ "REPLACE_OVER_ENEMIES", RA3SpecialAbilityUpdateModuleData::REPLACE_OVER_ENEMIES },
					{ "TRANSFER_EXPERIENCE", RA3SpecialAbilityUpdateModuleData::REPLACE_TRANSFER_EXPERIENCE },
				};
				if (!src.specialPowerTemplate.empty())
					sa->m_specialPowerTemplate = findRA3SpecialPowerForBind(src.specialPowerTemplate);
				if (!src.weaponName.empty() && TheWeaponStore)
					sa->m_weapon = TheWeaponStore->findWeaponTemplate(AsciiString(src.weaponName.c_str()));
				if (src.hasStartAbilityRange)
					sa->m_startAbilityRange = iniQuantizeNum(src.startAbilityRange);
				if (src.hasUnpackTime)
					sa->m_unpackTime = abilityMsToFrames(src.unpackTimeMs);
				if (src.hasPackTime)
					sa->m_packTime = abilityMsToFrames(src.packTimeMs);
				if (src.hasBusyTime)
					sa->m_busyTime = msToFramesDuration(src.busyTimeMs);
				if (!src.unpackConditions.empty())
					bindModelConditions(src.unpackConditions, sa->m_unpackConditions);
				if (!src.activeConditions.empty())
					bindModelConditions(src.activeConditions, sa->m_activeConditions);
				if (!src.unpackingConditions.empty())
					bindModelConditions(src.unpackingConditions, sa->m_unpackingConditions);
				if (!src.packingConditions.empty())
					bindModelConditions(src.packingConditions, sa->m_packingConditions);
				if (!src.specialWeaponConditions.empty())
					bindModelConditions(src.specialWeaponConditions, sa->m_specialWeaponConditions);
				sa->m_faceTarget = src.faceTarget ? TRUE : FALSE;
				sa->m_weaponSlotId = src.weaponSlotId;
				sa->m_weaponSlotOrdering = src.weaponSlotOrdering;
				if (!src.triggerSound.empty())
					sa->m_triggerSound = src.triggerSound.c_str();
				for (const std::string &ts : src.triggerStatus)
					sa->m_triggerStatus.push_back(AsciiString(ts.c_str()));
				for (const std::string &es : src.exitClearStatus)
					sa->m_exitClearStatus.push_back(AsciiString(es.c_str()));
				sa->m_dominateRadius = iniQuantizeNum(src.dominateRadius);
				if (!src.dominateFilter.empty())
					sa->m_dominateFilter.parseString(src.dominateFilter.c_str());
				if (!src.dominatedFX.empty() && TheSageFXListStore)
					sa->m_dominatedFX = TheSageFXListStore->findFXList(src.dominatedFX.c_str());
				for (const std::string &rw : src.replaceWith)
					sa->m_replaceWith.push_back(AsciiString(rw.c_str()));
				if (!src.projectileReplaceOCL.empty() && TheRA3ObjectCreationListStore)
					sa->m_projectileReplaceOCL = TheRA3ObjectCreationListStore->findObjectCreationList(src.projectileReplaceOCL.c_str());
				if (src.hasReplaceUnpackTime)
					sa->m_replaceUnpackTime = msToFramesDuration(src.replaceUnpackTimeMs);
				if (src.hasRA3ReplaceUnpackFrames)
					sa->m_ra3ReplaceUnpackFrames = src.ra3ReplaceUnpackFrames;
				if (!src.replaceOptions.empty())
				{
					UnsignedInt rbits = 0;
					for (const std::string &ro : src.replaceOptions)
					{
						for (size_t i = 0; i < ARRAY_SIZE(kReplaceOptions); ++i)
							if (_stricmp(ro.c_str(), kReplaceOptions[i].name) == 0)
								rbits |= kReplaceOptions[i].bit;
					}
					sa->m_replaceOptions = rbits;
				}
				for (const std::string &as : src.assemble)
					sa->m_assemble.push_back(AsciiString(as.c_str()));
				if (src.hasAssemblyTime)
					sa->m_assemblyTime = msToFramesDuration(src.assemblyTimeMs);
				if (!src.assemblyCondition.empty())
					sa->m_assemblyCondition = src.assemblyCondition.c_str();
				sa->m_busyDuringAssembly = src.busyDuringAssembly ? TRUE : FALSE;
				if (!src.chainedPower.empty())
					sa->m_chainedPower = findRA3SpecialPowerForBind(src.chainedPower);
				if (!src.switchLocomotors.empty())
				{
					const int sw = indexInList(src.switchLocomotors.c_str(), kSwitchLocomotorNames);
					if (sw >= 0)
						sa->m_switchLocomotors = sw;
				}
				sa->m_landingRange = iniQuantizeNum(src.landingRange);
				sa->m_teleport = src.teleport ? TRUE : FALSE;
				sa->m_teleportMaxDistance = iniQuantizeNum(src.teleportMaxDistance);
				sa->m_teleportHeight = iniQuantizeNum(src.teleportHeight);
				if (!src.sourceWeapon.empty() && TheWeaponStore)
					sa->m_sourceWeapon = TheWeaponStore->findWeaponTemplate(AsciiString(src.sourceWeapon.c_str()));
				if (!src.destinationWeapon.empty() && TheWeaponStore)
					sa->m_destinationWeapon = TheWeaponStore->findWeaponTemplate(AsciiString(src.destinationWeapon.c_str()));
				sa->m_reconstitute = src.reconstitute ? TRUE : FALSE;
				sa->m_mustFinish = src.mustFinish ? TRUE : FALSE;
				sa->m_busyDuringUnpack = src.busyDuringUnpack ? TRUE : FALSE;
				sa->m_busyDuringPack = src.busyDuringPack ? TRUE : FALSE;
				if (src.hasBusyTimeR4)
					sa->m_busyTimeR4 = msToFramesDuration(src.busyTimeR4Ms);
				if (src.hasFreezeTime)
					sa->m_freezeTime = msToFramesDuration(src.freezeTimeMs);
				for (const std::string &ts : src.triggerStatusR4)
					sa->m_triggerStatusR4.push_back(AsciiString(ts.c_str()));
				for (const std::string &es : src.exitClearStatusR4)
					sa->m_exitClearStatusR4.push_back(AsciiString(es.c_str()));
				if (!src.abilityOptionBits.empty())
					bindAbilityOptions(src.abilityOptionBits, sa->m_abilityOptions);
				if (src.hasParalyzeAbortTime)
					sa->m_paralyzeAbortTime = msToFramesDuration(src.paralyzeAbortTimeMs);
				if (src.hasClearTriggerDistance)
					sa->m_clearTriggerDistance = iniQuantizeNum(src.clearTriggerDistance);
				if (src.hasBeamDuration)
					sa->m_beamDuration = msToFramesDuration(src.beamDurationMs);
				sa->m_beamSweepDistance = iniQuantizeNum(src.beamSweepDistance);
				if (src.hasBeamDamageInterval)
					sa->m_beamDamageInterval = msToFramesDuration(src.beamDamageIntervalMs);
				sa->m_beamOptions = src.beamOptions;
				for (int lid : src.beamLaserIds)
					sa->m_beamLaserIds.push_back(lid);
				sa->m_beamDissipateOnDead = src.beamDissipateOnDead ? TRUE : FALSE;
				if (src.hasMinimumUnpackTime)
					sa->m_minimumUnpackTime = msToFramesDuration(src.minimumUnpackTimeMs);
				if (src.hasPreparationTime)
					sa->m_prepTime = abilityMsToFrames(src.preparationTimeMs);
				if (src.hasPersistentPrepTime)
					sa->m_persistentPrepTime = abilityMsToFrames(src.persistentPrepTimeMs);
				if (src.hasPersistentCount)
					sa->m_persistentCount = src.persistentCount;
				sa->m_rechargeOnExit = src.startRechargeOnExit ? TRUE : FALSE;
				if (!src.packSound.empty())
					sa->m_packSound = src.packSound.c_str();
				if (!src.unpackSound.empty())
					sa->m_unpackSound = src.unpackSound.c_str();
				sa->m_requireAndSpendTiberium = src.requireAndSpendTiberium;
				for (const auto &ap : src.activatePowers)
				{
					const RA3SpecialPowerTemplate *spt = findRA3SpecialPowerForBind(ap.first);
					if (spt != nullptr)
					{
						RA3SpecialAbilityUpdateModuleData::Activated act = { spt, ap.second };
						sa->m_activated.push_back(act);
					}
				}
				if (src.hasPreTriggerUnstealthTime)
					sa->m_preTriggerUnstealth = abilityMsToFrames(src.preTriggerUnstealthTimeMs);
				sa->m_timeVariation = iniQuantizeNum(src.packUnpackVariationFactor);
				sa->m_packingVariation = src.unpackingVariation;
				if (src.hasParalyzeDoneTime)
					sa->m_paralyzeDoneTime = abilityMsToFrames(src.paralyzeDoneTimeMs);
				sa->m_triggerXP = src.awardXPForTriggering;
				if (!src.triggerAttributeModifier.empty())
					sa->m_triggerModifier = src.triggerAttributeModifier.c_str();
				if (src.hasAttributeModifierDuration)
					sa->m_triggerModifierTime = abilityMsToFrames(src.attributeModifierDurationMs);
				sa->m_fleeRange = iniQuantizeNum(src.fleeRangeAfterCompletion);
				if (ms.className == "CC3StoreObjectsSpecialPower")
					static_cast<CC3StoreObjectsSpecialPowerModuleData *>(sa)->m_radius = iniQuantizeNum(src.cc3Radius);
				else if (ms.className == "CC3TiberiumThiefSpecialAbilityUpdate")
				{
					CC3TiberiumThiefSpecialAbilityUpdateModuleData *ttd = static_cast<CC3TiberiumThiefSpecialAbilityUpdateModuleData *>(sa);
					ttd->m_tiberiumStolenPerUpdate = src.thiefStolenPerUpdate;
					ttd->m_delayBetweenTheftsSeconds = iniQuantizeNum(src.thiefDelaySec);
					ttd->m_tiberiumCapacity = src.thiefCapacity;
					assignAsciiVec(src.thiefStatusWhenNotEmpty, ttd->m_objectStatusWhenNotEmpty);
					if (!src.thiefModelCondWhenNotEmpty.empty())
						bindModelConditions(src.thiefModelCondWhenNotEmpty, ttd->m_modelConditionWhenNotEmpty);
				}
				else if (ms.className == "RA3TeleportToCasterSpecialPower" ||
				         ms.className == "CC3TeleportToCasterSpecialPower")
				{
					RA3TeleportToCasterSpecialPowerModuleData *tp = static_cast<RA3TeleportToCasterSpecialPowerModuleData *>(sa);
					tp->m_minRadius = iniQuantizeNum(src.teleportMinRadius);
					tp->m_maxRadius = iniQuantizeNum(src.teleportMaxRadius);
					tp->m_killInBadSpot = src.teleportKillInBadSpot ? TRUE : FALSE;
					if (!src.teleportTriggerFX.empty() && TheSageFXListStore)
						tp->m_triggerFX = TheSageFXListStore->findFXList(src.teleportTriggerFX.c_str());
					if (!src.teleportTargetFX.empty() && TheSageFXListStore)
						tp->m_targetFX = TheSageFXListStore->findFXList(src.teleportTargetFX.c_str());
				}
				else if (ms.className == "RA3DominateEnemySpecialPower" || ms.className == "CC3DominateEnemySpecialPower")
				{
					RA3DominateEnemySpecialPowerModuleData *dom = static_cast<RA3DominateEnemySpecialPowerModuleData *>(sa);
					if (src.hasDominatePermanentlyConvert)
						dom->m_permanentlyConvert = src.dominatePermanentlyConvert ? TRUE : FALSE;
					if (!src.dominateTriggerFX.empty() && TheSageFXListStore)
						dom->m_triggerFX = TheSageFXListStore->findFXList(src.dominateTriggerFX.c_str());
					if (!src.dominateFiringFX.empty() && TheSageFXListStore)
						dom->m_firingFX = TheSageFXListStore->findFXList(src.dominateFiringFX.c_str());
				}
				else if (ms.className == "RA3SwitchLocomotorsSpecialAbilityUpdate" ||
				         ms.className == "CC3SwitchLocomotorsSpecialAbilityUpdate")
				{
					RA3SwitchLocomotorsSpecialAbilityUpdateModuleData *swd = static_cast<RA3SwitchLocomotorsSpecialAbilityUpdateModuleData *>(sa);
					swd->m_useUpgradedLocomotor = src.useUpgradedLocomotor ? TRUE : FALSE;
					swd->m_triggersFlight = src.triggersFlight ? TRUE : FALSE;
					swd->m_triggersLanding = src.triggersLanding ? TRUE : FALSE;
				}
				else if (ms.className == "RA3GiveOrRestoreUpgradeSpecialPower" ||
				         ms.className == "CC3GiveOrRestoreUpgradeSpecialPower")
				{
					RA3GiveOrRestoreUpgradeSpecialPowerModuleData *gd = static_cast<RA3GiveOrRestoreUpgradeSpecialPowerModuleData *>(sa);
					if (!src.upgradeToGive.empty())
						gd->m_upgrade = src.upgradeToGive.c_str();
				}
				else if (ms.className == "RA3CloneStoredObjectsSpecialPower" ||
				         ms.className == "CC3CloneStoredObjectsSpecialPower")
				{
					RA3CloneStoredObjectsSpecialPowerModuleData *cd = static_cast<RA3CloneStoredObjectsSpecialPowerModuleData *>(sa);
					cd->m_minRadius = iniQuantizeNum(src.cloneMinRadius);
					cd->m_maxRadius = iniQuantizeNum(src.cloneMaxRadius);
					cd->m_lifetime = iniQuantizeNum(src.cloneLifetimeSec);
					if (!src.cloneModifier.empty())
						cd->m_modifier = src.cloneModifier.c_str();
					if (!src.cloneTriggerFX.empty() && TheSageFXListStore)
						cd->m_triggerFX = TheSageFXListStore->findFXList(src.cloneTriggerFX.c_str());
					if (!src.cloneTargetFX.empty() && TheSageFXListStore)
						cd->m_targetFX = TheSageFXListStore->findFXList(src.cloneTargetFX.c_str());
				}
				else if (ms.className == "RA3RadarScanMapSpecialAbilityUpdate" ||
				         ms.className == "CC3RadarScanMapSpecialAbilityUpdate")
				{
					RA3RadarScanMapSpecialAbilityUpdateModuleData *rd = static_cast<RA3RadarScanMapSpecialAbilityUpdateModuleData *>(sa);
					for (const auto &sf : src.scanFilters)
					{
						RA3RadarScanMapSpecialAbilityUpdateModuleData::ScanFilter dst;
						dst.notOwn = sf.notOwn ? TRUE : FALSE;
						dst.kinds = sf.kinds;
						assignAsciiVec(sf.statuses, dst.statuses);
						for (const std::string &cn : sf.conditions)
						{
							const Int bit = ModelConditionFlags::getSingleBitFromName(cn.c_str());
							if (bit >= 0)
								dst.conditions.set((ModelConditionFlagType)bit, 1);
						}
						rd->m_filters.push_back(std::move(dst));
					}
				}
				break;
			}
			case Sage::BinaryModuleSpec::MOD_SPECIAL_POWER_MODULE:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				const auto &src = *static_cast<const Sage::BinarySpecialPowerModuleSpec *>(ms.ext.get());
				const bool isRA3SP = (ms.className == "RA3SpecialPowerModule" ||
				                      ms.className == "RA3CombineSpecialPower" || ms.className == "RA3UncombineSpecialPower" ||
				                      ms.className == "CC3CombineSpecialPowerModule" || ms.className == "CC3UncombineSpecialPowerModule" ||
				                      ms.className == "RA3ReturnToDockSpecialPower" || ms.className == "CC3ReturnToDockSpecialPower" ||
				                      ms.className == "RA3ActivateModuleSpecialPower" ||
				                      ms.className == "RA3ReturnToProducerSpecialPower" ||
				                      ms.className == "RA3RecallUnitsSpecialPower" ||
				                      ms.className == "RA3OCLSpecialPower" || ms.className == "CC3OCLSpecialPower" ||
				                      ms.className == "RA3GrantUpgradeAreaSpecialPower" || ms.className == "CC3GrantUpgradeAreaSpecialPower" ||
				                      ms.className == "RA3RadarJamSpecialPower" || ms.className == "CC3RadarJamSpecialPower" ||
				                      ms.className == "RA3RadarHackSpecialPower" || ms.className == "CC3RadarHackSpecialPower" ||
				                      ms.className == "RA3PlayerUpgradeSpecialPower" ||
				                      ms.className == "RA3GiveProductionBonusSpecialPower");
				if (isRA3SP)
				{
					RA3SpecialPowerModuleData *ra3Sp = static_cast<RA3SpecialPowerModuleData *>(md);
					bindRA3SpecialPowerBaseData(src.base, ra3Sp);
					if (ms.className == "RA3ActivateModuleSpecialPower")
					{
						RA3ActivateModuleSpecialPowerModuleData *actSp = static_cast<RA3ActivateModuleSpecialPowerModuleData *>(md);
						for (const auto &am : src.activateModules)
						{
							RA3ActivateModuleSpecialPowerModuleData::ActivateModuleEntry entry;
							entry.moduleId = am.first.c_str();
							entry.deactivate = am.second ? TRUE : FALSE;
							actSp->m_modules.push_back(entry);
						}
					}
					else if (ms.className == "RA3RecallUnitsSpecialPower")
					{
						RA3RecallUnitsSpecialPowerModuleData *recSp = static_cast<RA3RecallUnitsSpecialPowerModuleData *>(md);
						recSp->m_maxAircraftToRecall = src.base.ra3MaxAircraftToRecall;
						recSp->m_playReturnVoice = src.base.ra3PlayReturnVoice ? TRUE : FALSE;
					}
					else if (ms.className == "RA3OCLSpecialPower" || ms.className == "CC3OCLSpecialPower")
					{
						RA3OCLSpecialPowerModuleData *oclSp = static_cast<RA3OCLSpecialPowerModuleData *>(md);
						static const char *const kRA3OCLCreateLocNames[] = {
							"CREATE_AT_EDGE_NEAR_SOURCE", "CREATE_AT_EDGE_NEAR_TARGET", "CREATE_AT_LOCATION",
							"USE_OWNER_OBJECT", "CREATE_ABOVE_LOCATION", "CREATE_AT_EDGE_FARTHEST_FROM_TARGET",
							"RA3_CREATE_AT_EDGE_ALONG_PATH_LINE", "CREATE_AT_EDGE_NEAR_TARGET_AND_MOVE_TO_LOCATION", nullptr
						};
						for (const auto &uo : src.upgradeOCLs)
						{
							RA3OCLSpecialPowerModuleData::Upgrades u;
							u.m_playerTech = TheRA3PlayerTechStore ? TheRA3PlayerTechStore->findPlayerTech(AsciiString(uo.first.c_str())) : nullptr;
							u.m_ocl = TheRA3ObjectCreationListStore ? TheRA3ObjectCreationListStore->findObjectCreationList(uo.second.c_str()) : nullptr;
							oclSp->m_upgradeOCL.push_back(u);
						}
						if (!src.defaultOCL.empty() && TheRA3ObjectCreationListStore)
							oclSp->m_defaultOCL = TheRA3ObjectCreationListStore->findObjectCreationList(src.defaultOCL.c_str());
						if (!src.createLocation.empty())
						{
							const int locIdx = indexInList(src.createLocation.c_str(), kRA3OCLCreateLocNames);
							if (locIdx >= 0 && locIdx < RA3_OCL_CREATE_LOC_COUNT)
								oclSp->m_createLoc = (RA3OCLCreateLocType)locIdx;
						}
						if (!src.referenceObject.empty())
							oclSp->m_referenceThingName = src.referenceObject.c_str();
						oclSp->m_isOCLAdjustPositionToPassable = src.adjustPositionToPassable ? TRUE : FALSE;
						if (!src.ra3DestinationOCL.empty() && TheRA3ObjectCreationListStore)
							oclSp->m_destinationOCL = TheRA3ObjectCreationListStore->findObjectCreationList(src.ra3DestinationOCL.c_str());
						if (src.hasRA3CreateLocationOffset) oclSp->m_createOffset = SageBinaryBinder::iniQuantizeNum(src.ra3CreateLocationOffset);
						if (!src.ra3NearestSecondary.empty()) oclSp->m_nearestSecondary.parseString(src.ra3NearestSecondary.c_str());
						if (src.hasPlace) oclSp->m_place = src.place;
					}
					else if (ms.className == "RA3GrantUpgradeAreaSpecialPower" || ms.className == "CC3GrantUpgradeAreaSpecialPower")
					{
						RA3GrantUpgradeAreaSpecialPowerModuleData *gd = static_cast<RA3GrantUpgradeAreaSpecialPowerModuleData *>(md);
						gd->m_radius = iniQuantizeNum(src.grantRadius);
						if (!src.grantAcceptFilter.empty())
							gd->m_filter.parseString(src.grantAcceptFilter.c_str());
						assignAsciiVec(src.grantUpgrades, gd->m_upgrades);
					}
					else if (ms.className == "RA3RadarJamSpecialPower" || ms.className == "CC3RadarJamSpecialPower")
					{
						RA3RadarJamSpecialPowerModuleData *jd = static_cast<RA3RadarJamSpecialPowerModuleData *>(md);
						if (src.hasRadarDuration)
							jd->m_duration = (src.radarDurationMs * 15u / 1000u) * (UnsignedInt)(LOGICFRAMES_PER_SECOND / 15);
						jd->m_radius = iniQuantizeNum(src.jamRadius);
					}
					else if (ms.className == "RA3RadarHackSpecialPower" || ms.className == "CC3RadarHackSpecialPower")
					{
						RA3RadarHackSpecialPowerModuleData *hd = static_cast<RA3RadarHackSpecialPowerModuleData *>(md);
						if (src.hasRadarDuration)
							hd->m_duration = (src.radarDurationMs * 15u / 1000u) * (UnsignedInt)(LOGICFRAMES_PER_SECOND / 15);
					}
					else if (ms.className == "RA3PlayerUpgradeSpecialPower")
					{
						RA3PlayerUpgradeSpecialPowerModuleData *pd = static_cast<RA3PlayerUpgradeSpecialPowerModuleData *>(md);
						assignAsciiVec(src.grantUpgrades, pd->m_upgradeNames);
					}
					else if (ms.className == "RA3GiveProductionBonusSpecialPower")
					{
						RA3GiveProductionBonusSpecialPowerModuleData *bd = static_cast<RA3GiveProductionBonusSpecialPowerModuleData *>(md);
						bd->m_buildCostBonus = iniQuantizeNum(src.buildCostBonus);
						bd->m_buildCostBonusAllies = iniQuantizeNum(src.buildCostBonusAllies);
						bd->m_buildTimeBonus = iniQuantizeNum(src.buildTimeBonus);
						bd->m_buildTimeBonusAllies = iniQuantizeNum(src.buildTimeBonusAllies);
						bd->m_harvesterBonus = iniQuantizeNum(src.harvesterBonus);
						bd->m_harvesterBonusAllies = iniQuantizeNum(src.harvesterBonusAllies);
					}
				}
				else
				{
					SpecialPowerModuleData *sp = static_cast<SpecialPowerModuleData *>(md);
					bindZHSpecialPowerBaseData(src.base, sp);
					if (src.isOCLPower)
					{
						OCLSpecialPowerModuleData *oclSp = static_cast<OCLSpecialPowerModuleData *>(md);
						static const char *const kZHOCLCreateLocNames[] = {
							"CREATE_AT_EDGE_NEAR_SOURCE", "CREATE_AT_EDGE_NEAR_TARGET", "CREATE_AT_LOCATION",
							"USE_OWNER_OBJECT", "CREATE_ABOVE_LOCATION", "CREATE_AT_EDGE_FARTHEST_FROM_TARGET",
							nullptr
						};
						for (const auto &uo : src.upgradeOCLs)
						{
							OCLSpecialPowerModuleData::Upgrades u;
							u.m_science = INI::scanScience(uo.first.c_str());
							u.m_ocl = TheObjectCreationListStore ? TheObjectCreationListStore->findObjectCreationList(uo.second.c_str()) : nullptr;
							oclSp->m_upgradeOCL.push_back(u);
						}
						if (!src.defaultOCL.empty() && TheObjectCreationListStore)
							oclSp->m_defaultOCL = TheObjectCreationListStore->findObjectCreationList(src.defaultOCL.c_str());
						if (!src.createLocation.empty())
						{
							const int locIdx = indexInList(src.createLocation.c_str(), kZHOCLCreateLocNames);
							if (locIdx >= 0 && locIdx < OCL_CREATE_LOC_COUNT)
								oclSp->m_createLoc = (OCLCreateLocType)locIdx;
						}
						if (!src.referenceObject.empty())
							oclSp->m_referenceThingName = src.referenceObject.c_str();
						oclSp->m_isOCLAdjustPositionToPassable = src.adjustPositionToPassable ? TRUE : FALSE;
					}
				}
				break;
			}
			case Sage::BinaryModuleSpec::MOD_CONTAIN_FAMILY:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				bindContainFamilyData(*static_cast<const Sage::BinaryContainFamilySpec *>(ms.ext.get()), ms.className, md);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_SLOWDEATH_AND_STRUCT_FAMILY:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				bindSlowDeathAndStructData(*static_cast<const Sage::BinarySlowDeathAndStructSpec *>(ms.ext.get()), ms.className, md);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_PART5_AND_CRATE_FAMILY:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				bindPart5AndCrateData(*static_cast<const Sage::BinaryPart5AndCrateSpec *>(ms.ext.get()), ms.className, md);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_RA3_POWER_DRONE_INTEL_FAMILY:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				bindRA3PowerDroneIntelData(*static_cast<const Sage::BinaryRA3PowerDroneIntelSpec *>(ms.ext.get()), md);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_RA3_COMBAT_ABILITY_FAMILY:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				bindRA3CombatAbilityData(*static_cast<const Sage::BinaryRA3CombatAbilitySpec *>(ms.ext.get()), md);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_CC3_FAMILY:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				bindCC3FamilyData(*static_cast<const Sage::BinaryCC3ModuleSpec *>(ms.ext.get()), ms.className, md);
				break;
			}
			case Sage::BinaryModuleSpec::MOD_STAGE_D1_AND_MISC:
			{
				md = TheModuleFactory->newModuleDataFromINI(nullptr, cls, MODULETYPE_BEHAVIOR, tag);
				if (!md || !ms.ext)
					throw INI_INVALID_DATA;
				const auto &src = *static_cast<const Sage::BinaryStageD1AndMiscSpec *>(ms.ext.get());
				switch (src.subKind)
				{
				case Sage::BinaryStageD1AndMiscSpec::SD1_GRANT_UPGRADE_CREATE:
				{
					RA3GrantUpgradeCreateModuleData *d = static_cast<RA3GrantUpgradeCreateModuleData *>(md);
					if (!src.strA.empty()) d->m_upgrade = src.strA.c_str();
					d->m_exemptUnderConstruction = src.b0 ? TRUE : FALSE;
					d->m_giveOnBuildComplete = src.b1 ? TRUE : FALSE;
					break;
				}
				case Sage::BinaryStageD1AndMiscSpec::SD1_UPGRADE_DIE:
				{
					RA3UpgradeDieModuleData *d = static_cast<RA3UpgradeDieModuleData *>(md);
					if (src.hasDieMux) bindRA3DieMuxData(src.dieMux, d->m_dieMuxData);
					if (!src.strA.empty()) d->m_upgrade = src.strA.c_str();
					break;
				}
				case Sage::BinaryStageD1AndMiscSpec::SD1_RA3_MINEFIELD:
				{
					RA3MinefieldBehaviorModuleData *d = static_cast<RA3MinefieldBehaviorModuleData *>(md);
					if (!src.strA.empty() && TheWeaponStore)
						d->m_detonationWeapon = TheWeaponStore->findWeaponTemplate(AsciiString(src.strA.c_str()));
					if (!src.strB.empty() && TheSageFXListStore)
						d->m_detonationFX = TheSageFXListStore->findFXList(src.strB.c_str());
					static const char *const kRA3MineDetonatedByNames[] = { "ALLIES", "ENEMIES", "NEUTRAL", "SAME_PLAYER", nullptr };
					UnsignedInt bits = 0;
					for (const std::string &tk : src.listA)
					{
						const int idx = indexInList(tk.c_str(), kRA3MineDetonatedByNames);
						if (idx >= 0) bits |= (1u << idx);
					}
					d->m_detonatedBy = bits;
					d->m_numVirtualMines = src.u0;
					if (src.hasF0) d->m_repeatDetonateMoveThresh = iniQuantizeNum(src.f0);
					break;
				}
				case Sage::BinaryStageD1AndMiscSpec::SD1_STRUCTURE_PLACEMENT:
				{
					RA3StructurePlacementBehaviorModuleData *d = static_cast<RA3StructurePlacementBehaviorModuleData *>(md);
					if (!src.strA.empty())
					{
						d->m_restrictedArea.shape = _stricmp(src.strA.c_str(), "BOX") == 0 ? 3
							: (_stricmp(src.strA.c_str(), "CYLINDER") == 0 ? 2 : 1);
						d->m_restrictedArea.major = iniQuantizeNum(src.f0);
						d->m_restrictedArea.minor = iniQuantizeNum(src.f1);
						d->m_restrictedArea.height = iniQuantizeNum(src.f2);
						d->m_restrictedArea.x = iniQuantizeNum(src.f3);
						d->m_restrictedArea.y = iniQuantizeNum(src.f4);
						d->m_restrictedArea.z = iniQuantizeNum(src.f5);
					}
					break;
				}
				case Sage::BinaryStageD1AndMiscSpec::SD1_FREEFALL_UPDATE:
				{
					RA3FreefallUpdateModuleData *d = static_cast<RA3FreefallUpdateModuleData *>(md);
					d->m_initialVelocity = iniQuantizeNum(src.f0);
					if (src.hasF1) d->m_acceleration = iniQuantizeNum(src.f1);
					d->m_terminalVelocity = iniQuantizeNum(src.f2);
					for (const std::string &cn : src.listA)
					{
						const Int bit = ModelConditionFlags::getSingleBitFromName(cn.c_str());
						if (bit >= 0) d->m_conditions.push_back(bit);
					}
					break;
				}
				case Sage::BinaryStageD1AndMiscSpec::SD1_HEIGHT_DIE_UPDATE:
				{
					RA3HeightDieUpdateModuleData *d = static_cast<RA3HeightDieUpdateModuleData *>(md);
					d->m_targetHeight = src.f0;
					d->m_initialDelayFrames = src.u0;
					d->m_targetHeightIncludesStructures = src.b0 ? TRUE : FALSE;
					d->m_onlyWhenMovingDown = src.b1 ? TRUE : FALSE;
					d->m_snapToGroundOnDeath = src.b2 ? TRUE : FALSE;
					break;
				}
				case Sage::BinaryStageD1AndMiscSpec::SD1_REPLACE_DRAW_MODULE:
				{
					RA3ReplaceDrawModuleBehaviorModuleData *d = static_cast<RA3ReplaceDrawModuleBehaviorModuleData *>(md);
					d->m_consumeItem = src.b0 ? TRUE : FALSE;
					break;
				}
				case Sage::BinaryStageD1AndMiscSpec::SD1_SWITCH_LOCOMOTOR_UPDATE:
				{
					RA3SwitchLocomotorUpdateModuleData *d = static_cast<RA3SwitchLocomotorUpdateModuleData *>(md);
					if (!src.strA.empty()) d->m_moduleId = src.strA.c_str();
					if (!src.strB.empty())
					{
						AsciiString set(_strnicmp(src.strB.c_str(), "SET_", 4) == 0 ? "" : "SET_");
						set.concat(src.strB.c_str());
						d->m_locomotorSet = indexInList(set.str(), kBinderLocomotorSetNames);
					}
					if (src.hasU0) d->m_updatePeriodFrames = src.u0;
					d->m_revealShroudRadius = iniQuantizeNum(src.f0);
					d->m_minimumHealth = src.f1;
					assignAsciiVec(src.listA, d->m_objectStatusWhileActive);
					if (!src.listB.empty()) bindModelConditions(src.listB, d->m_modelConditionWhileActive);
					break;
				}
				case Sage::BinaryStageD1AndMiscSpec::SD1_TIMED_OPACITY_UPDATE:
				{
					RA3TimedOpacityUpdateModuleData *d = static_cast<RA3TimedOpacityUpdateModuleData *>(md);
					if (!src.strA.empty()) d->m_moduleId = src.strA.c_str();
					if (src.hasF0) d->m_opacity = iniQuantizeNum(src.f0);
					if (src.hasU0) d->m_durationFrames = msToFramesDuration(src.u0);
					break;
				}
				case Sage::BinaryStageD1AndMiscSpec::SD1_SP_ASSIST_RESPONSE:
				{
					RA3SpecialPowerAssistResponseBehaviorModuleData *d = static_cast<RA3SpecialPowerAssistResponseBehaviorModuleData *>(md);
					if (!src.strA.empty()) d->m_specialPowerTemplate = findRA3SpecialPowerForBind(src.strA);
					assignAsciiVec(src.listA, d->m_assistStatus);
					break;
				}
				case Sage::BinaryStageD1AndMiscSpec::SD1_DYNAMICS_UPDATE:
				{
					RA3DynamicsUpdateModuleData *d = static_cast<RA3DynamicsUpdateModuleData *>(md);
					d->m_motion = src.i0;
					d->m_collision = src.i1;
					d->m_intuitiveCollision = src.i2;
					d->m_contactTag = src.i3;
					d->m_drawPriority = src.i4;
					d->m_hasVolume = src.b0 ? TRUE : FALSE;
					break;
				}
				case Sage::BinaryStageD1AndMiscSpec::SD1_PLAYER_POWER_MANAGER:
				{
					RA3PlayerPowerManagerBehaviorModuleData *d = static_cast<RA3PlayerPowerManagerBehaviorModuleData *>(md);
					if (!src.strA.empty()) d->m_specialPowerTemplate = findRA3SpecialPowerForBind(src.strA);
					if (!src.strB.empty()) d->m_onAvailableEvaEvent = src.strB.c_str();
					break;
				}
				case Sage::BinaryStageD1AndMiscSpec::SD1_LUA_EVENT_LIST:
				{
					RA3LUAEventListBehaviorModuleData *d = static_cast<RA3LUAEventListBehaviorModuleData *>(md);
					if (!src.strA.empty()) d->m_eventListName = src.strA.c_str();
					break;
				}
				case Sage::BinaryStageD1AndMiscSpec::SD1_BUILDING_BEHAVIOR:
				{
					RA3BuildingBehaviorModuleData *d = static_cast<RA3BuildingBehaviorModuleData *>(md);
					if (!src.strA.empty()) d->m_nightWindowObject = src.strA.c_str();
					if (!src.strB.empty()) d->m_fireWindowObject = src.strB.c_str();
					if (!src.strC.empty()) d->m_glowWindowObject = src.strC.c_str();
					if (!src.strD.empty()) d->m_nightFireWindowObject = src.strD.c_str();
					break;
				}
				case Sage::BinaryStageD1AndMiscSpec::SD1_TRACK_DAMAGE:
				{
					RA3TrackDamageModuleData *d = static_cast<RA3TrackDamageModuleData *>(md);
					if (src.hasU0) d->m_timeToTrackFrames = msToFramesDuration(src.u0);
					else if (src.u1 > 0) d->m_timeToTrackFrames = src.u1;
					d->m_instantWeaponsOnly = src.b0 ? TRUE : FALSE;
					break;
				}
				case Sage::BinaryStageD1AndMiscSpec::SD1_INVISIBILITY_BEHAVIOR:
				{
					RA3InvisibilityBehaviorModuleData *d = static_cast<RA3InvisibilityBehaviorModuleData *>(md);
					if (!src.strA.empty()) d->m_invisibilityTemplateName = src.strA.c_str();
					break;
				}
				}
				break;
			}
			case Sage::BinaryModuleSpec::MOD_INI_SNIPPET:
			default:
			{
				if (getenv("GGC_SAGE_ASSERT_NO_SNIPPET") && getenv("GGC_SAGE_ASSERT_NO_SNIPPET")[0] == '1')
				{
					fprintf(stderr, "[SNIPPET_FALLBACK] obj=%s cls=%s tag=%s\n%s\n",
						item.name.c_str(), ms.className.c_str(), ms.moduleTag.c_str(), ms.iniSnippet.c_str());
					fflush(stderr);
					throw INI_INVALID_DATA;
				}
				INI ini;
				AsciiString dbgName;
				dbgName.format("SageMod:%s:%s", item.name.c_str(), ms.moduleTag.c_str());
				md = ini.loadModuleDataFromSnippet(dbgName, ms.iniSnippet.c_str(), ms.iniSnippet.size(), cls, ms.moduleType, tag);
				break;
			}
			}

			if (!md)
				throw INI_INVALID_DATA;
			attachModuleToTemplate(tt, targetMI,
				tt->m_behaviorModuleInfo, tt->m_drawModuleInfo, tt->m_clientUpdateModuleInfo,
				isBody, modType, cls, tag, md);

			if ((int)(mIdx + 1) == item.bindLocomotorsAfterModuleIndex)
			{
				if (!item.ra3LocomotorSets.empty())
					bindRA3LocomotorSetsToTemplate(tt, item.ra3LocomotorSets);
				if (!item.locomotorSets.empty())
					bindLocomotorSetsToTemplate(tt, item.locomotorSets);
			}
		}

		// 9. UnitSpecificFX, Geometry, RA3Eva
		if (!item.perUnitFX.empty())
		{
			tt->m_perUnitFX.clear();
			for (const auto &fxPair : item.perUnitFX)
			{
				const FXList *fxl = TheFXListStore ? TheFXListStore->findFXList(fxPair.second.c_str()) : nullptr;
				tt->m_perUnitFX.insert(std::make_pair(AsciiString(fxPair.first.c_str()), fxl));
			}
		}
		if (item.hasGeometry)
		{
			if (item.isProjectileRawSphere)
			{
				RA3GeometryInfo::setRaw(tt->m_geometryInfo, GEOMETRY_SPHERE, item.geometryIsSmall ? TRUE : FALSE,
					1.0f, iniQuantizeNum(item.geometryMajorRadius), 1.0f, std::vector<RA3GeometryShape>());
			}
			else
			{
				std::vector<RA3GeometryShape> shapes;
				shapes.reserve(item.ra3Shapes.size());
				for (const Sage::BinaryGeometryShapeSpec &gs : item.ra3Shapes)
				{
					RA3GeometryShape s;
					s.type = mapGeometryType(gs.type);
					s.height = iniQuantizeNum(gs.height);
					s.majorRadius = iniQuantizeNum(gs.majorRadius);
					s.minorRadius = iniQuantizeNum(gs.minorRadius);
					s.x = iniQuantizeNum(gs.x);
					s.y = iniQuantizeNum(gs.y);
					s.z = iniQuantizeNum(gs.z);
					s.nameKey = (!gs.name.empty() && TheNameKeyGenerator) ? (Int)TheNameKeyGenerator->nameToKey(gs.name.c_str()) : 0;
					shapes.push_back(s);
				}
				RA3GeometryInfo::setRaw(tt->m_geometryInfo, mapGeometryType(item.geometryType), item.geometryIsSmall ? TRUE : FALSE,
					iniQuantizeNum(item.geometryHeight), iniQuantizeNum(item.geometryMajorRadius), iniQuantizeNum(item.geometryMinorRadius),
					shapes);
			}
		}
		gameObject.m_geometryInfo.m_highestOwnPoint = iniQuantizeNum(item.ra3HighestOwnPoint);
		for (const Sage::BinaryObjectItem::ContactPt &cp : item.ra3ContactPoints)
		{
			Coord3D pt;
			pt.x = iniQuantizeNum(cp.x);
			pt.y = iniQuantizeNum(cp.y);
			pt.z = iniQuantizeNum(cp.z);
			gameObject.m_geometryInfo.m_contactPoints.push_back(pt);
		}
		for (const Sage::BinaryObjectItem::AimShape &as : item.ra3AimShapes)
		{
			RA3GeometryInfo::AimShape s;
			s.at.x = iniQuantizeNum(as.x);
			s.at.y = iniQuantizeNum(as.y);
			s.at.z = iniQuantizeNum(as.z);
			s.height = iniQuantizeNum(as.height);
			s.active = as.active ? TRUE : FALSE;
			s.points = as.points ? TRUE : FALSE;
			gameObject.m_geometryInfo.m_aimShapes.push_back(s);
		}
		if (item.buildability)
		{
			const Sage::BinaryBuildabilitySpec &src = *item.buildability;
			RA3ProjectedBuildabilityInfo &info = gameObject.makeProjectedBuildability();
			if (!src.placementType.empty())
				info.m_placementType = src.placementType.c_str();
			if (!src.queueType.empty())
				info.m_queueType = src.queueType.c_str();
			if (src.hasBuildOn)
				info.m_buildOn = src.buildOnMask;
			for (const auto &as : src.areas)
			{
				RA3ProjectedBuildabilityInfo::Area a;
				a.radiusX = iniQuantizeNum(as.radiusX);
				a.radiusY = iniQuantizeNum(as.radiusY);
				a.heightVariation = iniQuantizeNum(as.heightVariation);
				assignAsciiVec(as.types, a.types);
				assignAsciiVec(as.objects, a.objects);
				a.only = as.only ? TRUE : FALSE;
				info.m_areas.push_back(std::move(a));
			}
			if (src.placementShape.shape != 0)
			{
				RA3GeometryInfo::PlacementShape &shape = gameObject.m_geometryInfo.m_placementShape;
				shape.shape = src.placementShape.shape;
				shape.major = iniQuantizeNum(src.placementShape.major);
				shape.minor = iniQuantizeNum(src.placementShape.minor);
				shape.height = iniQuantizeNum(src.placementShape.height);
				shape.x = iniQuantizeNum(src.placementShape.x);
				shape.y = iniQuantizeNum(src.placementShape.y);
				shape.z = iniQuantizeNum(src.placementShape.z);
			}
		}
		if (item.hasRA3HealthBoxHeight)
			gameObject.m_healthBoxHeight = iniQuantizeNum(item.ra3HealthBoxHeight);
		if (item.hasRA3HealthBoxOffset)
			gameObject.m_healthBoxOffset = iniQuantizeNum(item.ra3HealthBoxOffset);
		for (const auto &ev : item.ra3Eva)
			gameObject.m_eva.push_back(std::make_pair(AsciiString(ev.first.c_str()), AsciiString(ev.second.c_str())));

		gameObject.applyToEngine(*tt);
		tt->validate();
	}
}
