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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: ModuleFactory.cpp ////////////////////////////////////////////////////////////////////////
// Author: Colin Day, September 2001
// Desc:	 TheModuleFactory is where we actually instance modules for objects
//				 and drawables.  Those modules are things such as an UpdateModule
//			   or DamageModule or DrawModule etc.
//
//				 TheModuleFactory will contain a list of ModuleTemplates, when we
//				 request a new module, we will look for that template in our
//				 list and create it
//
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Module.h"
#include "Common/ModuleFactory.h"
#include "Common/NameKeyGenerator.h"

// behavior includes
#include "GameLogic/Module/AutoHealBehavior.h"
#include "GameLogic/Module/GrantStealthBehavior.h"
#include "GameLogic/Module/NeutronBlastBehavior.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/BridgeBehavior.h"
#include "GameLogic/Module/BridgeScaffoldBehavior.h"
#include "GameLogic/Module/BridgeTowerBehavior.h"
#include "GameLogic/Module/CountermeasuresBehavior.h"
#include "GameLogic/Module/DumbProjectileBehavior.h"
#include "GameLogic/Module/InstantDeathBehavior.h"
#include "GameLogic/Module/SlowDeathBehavior.h"
#include "GameLogic/Module/HelicopterSlowDeathUpdate.h"
#include "GameLogic/Module/NeutronMissileSlowDeathUpdate.h"
#include "GameLogic/Module/CaveContain.h"
#include "GameLogic/Module/OpenContain.h"
#include "GameLogic/Module/OverchargeBehavior.h"
#include "GameLogic/Module/HealContain.h"
#include "GameLogic/Module/GarrisonContain.h"
#include "GameLogic/Module/InternetHackContain.h"
#include "GameLogic/Module/RailedTransportContain.h"
#include "GameLogic/Module/RiderChangeContain.h"
#include "GameLogic/Module/TransportContain.h"
#include "GameLogic/Module/MobNexusContain.h"
#include "GameLogic/Module/TunnelContain.h"
#include "GameLogic/Module/OverlordContain.h"
#include "GameLogic/Module/HelixContain.h"
#include "GameLogic/Module/ParachuteContain.h"
#ifdef ALLOW_SURRENDER
#include "GameLogic/Module/POWTruckBehavior.h"
#include "GameLogic/Module/PrisonBehavior.h"
#include "GameLogic/Module/PropagandaCenterBehavior.h"
#endif
#include "GameLogic/Module/PropagandaTowerBehavior.h"
#include "GameLogic/Module/BunkerBusterBehavior.h"
#include "GameLogic/Module/FireWeaponWhenDamagedBehavior.h"
#include "GameLogic/Module/FireWeaponWhenDeadBehavior.h"
#include "GameLogic/Module/GenerateMinefieldBehavior.h"
#include "GameLogic/Module/ParkingPlaceBehavior.h"
#include "GameLogic/Module/FlightDeckBehavior.h"
#include "GameLogic/Module/PoisonedBehavior.h"
#include "GameLogic/Module/RebuildHoleBehavior.h"
#include "GameLogic/Module/SupplyWarehouseCripplingBehavior.h"
#include "GameLogic/Module/TechBuildingBehavior.h"
#include "GameLogic/Module/MinefieldBehavior.h"
#include "GameLogic/Module/BattleBusSlowDeathBehavior.h"
#include "GameLogic/Module/JetSlowDeathBehavior.h"

// die includes
#include "GameLogic/Module/CreateCrateDie.h"
#include "GameLogic/Module/CreateObjectDie.h"
#include "GameLogic/Module/CrushDie.h"
#include "GameLogic/Module/DamDie.h"
#include "GameLogic/Module/DestroyDie.h"
#include "GameLogic/Module/EjectPilotDie.h"
#include "GameLogic/Module/FXListDie.h"
#include "GameLogic/Module/RebuildHoleExposeDie.h"
#include "GameLogic/Module/SpecialPowerCompletionDie.h"
#include "GameLogic/Module/UpgradeDie.h"
#include "GameLogic/Module/KeepObjectDie.h"

// logic update includes
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/AnimationSteeringUpdate.h"
#include "GameLogic/Module/AssistedTargetingUpdate.h"
#include "GameLogic/Module/BaseRegenerateUpdate.h"
#include "GameLogic/Module/BoneFXUpdate.h"
#include "GameLogic/Module/ChinookAIUpdate.h"
#include "GameLogic/Module/DefaultProductionExitUpdate.h"
#include "GameLogic/Module/DeletionUpdate.h"
#include "GameLogic/Module/SmartBombTargetHomingUpdate.h"
#include "GameLogic/Module/DeliverPayloadAIUpdate.h"
#include "GameLogic/Module/DozerAIUpdate.h"
#include "GameLogic/Module/DynamicGeometryInfoUpdate.h"
#include "GameLogic/Module/DynamicShroudClearingRangeUpdate.h"
#include "GameLogic/Module/EnemyNearUpdate.h"
#include "GameLogic/Module/FireSpreadUpdate.h"
#include "GameLogic/Module/FirestormDynamicGeometryInfoUpdate.h"
#include "GameLogic/Module/FireWeaponUpdate.h"
#include "GameLogic/Module/FlammableUpdate.h"
#include "GameLogic/Module/FloatUpdate.h"
#include "GameLogic/Module/TensileFormationUpdate.h"
#include "GameLogic/Module/HackInternetAIUpdate.h"
#include "GameLogic/Module/DeployStyleAIUpdate.h"
#include "GameLogic/Module/AssaultTransportAIUpdate.h"
#include "GameLogic/Module/HeightDieUpdate.h"
#include "GameLogic/Module/HordeUpdate.h"
#include "GameLogic/Module/JetAIUpdate.h"
#include "GameLogic/Module/ZHAIUpdate.h"
#include "GameLogic/Module/LaserUpdate.h"
#include "GameLogic/Module/PointDefenseLaserUpdate.h"
#include "GameLogic/Module/CleanupHazardUpdate.h"
#include "GameLogic/Module/AutoFindHealingUpdate.h"
#include "GameLogic/Module/CommandButtonHuntUpdate.h"
#include "GameLogic/Module/PilotFindVehicleUpdate.h"
#include "GameLogic/Module/DemoTrapUpdate.h"
#include "GameLogic/Module/ParticleUplinkCannonUpdate.h"
#include "GameLogic/Module/SpectreGunshipUpdate.h"
#include "GameLogic/Module/SpectreGunshipDeploymentUpdate.h"
#include "GameLogic/Module/BaikonurLaunchPower.h"
#include "GameLogic/Module/BattlePlanUpdate.h"
#include "GameLogic/Module/LifetimeUpdate.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3FireWeaponUpdate.h"
#include "GameLogic/Module/RA3WeaponScatterEffectUpdate.h"
#include "GameLogic/Module/RA3LaserScatterUpdate.h"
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
#include "GameLogic/Module/RA3DieOnProducerDeath.h"
#include "GameLogic/Module/RA3SlavedUpdate.h"
#include "GameLogic/Module/RA3SpawnedSlaveUpdate.h"
#include "GameLogic/Module/RA3SlaveWatcher.h"
#include "GameLogic/Module/RA3PassiveAreaEffect.h"
#include "GameLogic/Module/RA3BombardAreaUpdate.h"
#include "GameLogic/Module/RA3SuckUpObjectsUpdate.h"
#include "GameLogic/Module/RA3SqueezeFlingUpdate.h"
#include "GameLogic/Module/RA3DestroyObjectsUpdate.h"
#include "GameLogic/Module/RA3ParabolicCurveUpdate.h"
#include "GameLogic/Module/RA3StrafeAreaUpdate.h"
#include "GameLogic/Module/RA3StrafeChooser.h"
#include "GameLogic/Module/RA3LineSegmentDamageUpdate.h"
#include "GameLogic/Module/RA3StoreObjectsSpecialPower.h"
#include "GameLogic/Module/RA3TeleportStoredObjectsSpecialPower.h"
#include "GameLogic/Module/RA3TeleportStoredObjectsUpdate.h"
#include "GameLogic/Module/RA3AttributeModifierAuraUpdate.h"
#include "GameLogic/Module/RA3GatherEjectUpdate.h"
#include "GameLogic/Module/RA3EncloseUpdate.h"
#include "GameLogic/Module/RA3MonitorSpecialPowerTimerUpdate.h"
#include "GameLogic/Module/RA3RadarBehavior.h"
#include "GameLogic/Module/RA3CaptureAndGiveUpgrade.h"
#include "GameLogic/Module/RA3StancesBehavior.h"
#include "GameLogic/Module/RA3RunOffMapBehavior.h"
#include "GameLogic/Module/RA3SetLocomotorSpeedUpdate.h"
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
#include "GameLogic/Module/RA3EnergyDisablingBehavior.h"
#include "GameLogic/Module/RA3SelectiveVisibilityBehavior.h"
#include "GameLogic/Module/RA3UnitVisionBehavior.h"
#include "GameLogic/Module/RA3AudioLoopUpgrade.h"
#include "GameLogic/Module/RA3ActivatePowerOnCreate.h"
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
#include "GameLogic/Module/RA3EngineerContain.h"
#include "GameLogic/Module/RA3InfiltratorContain.h"
#include "GameLogic/Module/RA3SlaughterHordeContain.h"
#include "GameLogic/Module/RA3ToggleAbilityUpdate.h"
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
#include "GameLogic/Module/RA3MovementSpecialPower.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/RA3ActivateModuleSpecialPower.h"
#include "GameLogic/Module/RA3ReturnToProducerSpecialPower.h"
#include "GameLogic/Module/RA3RecallUnitsSpecialPower.h"
#include "GameLogic/Module/RA3OCLSpecialPower.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3MoneyGainAttachUpdate.h"
#include "GameLogic/Module/RA3AssignSlavesPower.h"
#include "GameLogic/Module/RA3EjectPassengersUpdate.h"
#include "GameLogic/Module/RA3StoreCurrentStateUpdate.h"
#include "GameLogic/Module/RA3ReconstituteStateSpecialAbility.h"
#include "GameLogic/Module/RA3LiftObjectUpdate.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"
#include "GameLogic/Module/RA3ProjectileUpdate.h"
#include "GameLogic/Module/RA3PhysicsBehavior.h"
#include "GameLogic/Module/RA3GrapplingHookUpdate.h"
#include "GameLogic/Module/RA3AssistedPlacementBehavior.h"
#include "GameLogic/Module/RA3AssistedPlacementInfoBehavior.h"
#include "GameLogic/Module/RA3OreMinerBehavior.h"
#include "GameLogic/Module/RA3OreNodeBehavior.h"
#include "GameLogic/Module/RA3QueueDockBehavior.h"
#include "GameLogic/Module/RA3ClusterBombUpdate.h"
#include "GameLogic/Module/CC3ClusterBombUpdate.h"
#include "GameLogic/Module/RA3RandomModelCondition.h"
#include "GameLogic/Module/CC3RandomModelCondition.h"
#include "GameLogic/Module/RA3WanderAIUpdate.h"
#include "GameLogic/Module/CC3WanderAIUpdate.h"
#include "GameLogic/Module/RA3LocomotorSetUpgrade.h"
#include "GameLogic/Module/CC3LocomotorSetUpgrade.h"
#include "GameLogic/Module/RA3StorePurchasedUpgradeBehavior.h"
#include "GameLogic/Module/CC3StorePurchasedUpgradeBehavior.h"
#include "GameLogic/Module/RA3RestrictSpecialPowerBehavior.h"
#include "GameLogic/Module/CC3RestrictSpecialPowerBehavior.h"
#include "GameLogic/Module/RA3HelicopterSlowDeathBehavior.h"
#include "GameLogic/Module/CC3HelicopterSlowDeathBehavior.h"
#include "GameLogic/Module/RA3SwitchLocomotorsSpecialAbilityUpdate.h"
#include "GameLogic/Module/CC3SwitchLocomotorsSpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3BeamTargetBehavior.h"
#include "GameLogic/Module/CC3BeamTargetBehavior.h"
#include "GameLogic/Module/CC3LargeGroupAudioUpdate.h"
#include "GameLogic/Module/CC3SharedSubmodules.h"
#include "GameLogic/Module/RA3SpecialDisguiseUpdate.h"
#include "GameLogic/Module/RA3InvisibilityBroadcastUpdate.h"
#include "GameLogic/Module/RA3CircularDamageUpdate.h"
#include "GameLogic/Module/RA3ConvergingLaserStateModule.h"
#include "GameLogic/Module/RA3DamageSphereUpdate.h"
#include "GameLogic/Module/RA3LaserStateModule.h"
#include "GameLogic/Module/RA3LinearDamageUpdate.h"
#include "GameLogic/Module/RA3StreamStateModule.h"
#include "GameLogic/Module/RA3SweepingLaserStateModule.h"
#include "GameLogic/Module/RA3ShieldSphereUpdate.h"
#include "GameLogic/Module/RA3YurikoShieldSphereUpdate.h"
#include "GameLogic/Module/RA3FireWeaponCollide.h"
#include "GameLogic/Module/RA3MagneticEffectUpdate.h"
#include "GameLogic/Module/RA3FreefallUpdate.h"
#include "GameLogic/Module/RA3HeightDieUpdate.h"
#include "GameLogic/Module/RA3StoreTemplateIDBehavior.h"
#include "GameLogic/Module/RA3ReplaceDrawModuleBehavior.h"
#include "GameLogic/Module/RA3StructurePlacementBehavior.h"
#include "GameLogic/Module/RA3SwitchLocomotorUpdate.h"
#include "GameLogic/Module/RA3TimedOpacityUpdate.h"
#include "GameLogic/Module/RA3PlayerUpgradeSpecialPower.h"
#include "GameLogic/Module/RA3GiveProductionBonusSpecialPower.h"
#include "GameLogic/Module/RA3DynamicsUpdate.h"
#include "GameLogic/Module/RA3PlayerPowerManagerBehavior.h"
#include "GameLogic/Module/RA3LUAEventListBehavior.h"
#include "GameLogic/Module/RA3BuildingBehavior.h"
#include "GameLogic/Module/RA3SubStructureBehavior.h"
#include "GameLogic/Module/RA3SubStructureStorageBehavior.h"
#include "GameLogic/Module/RA3ProductionUpdateInfo.h"
#include "GameLogic/Module/RA3TrackDamage.h"
#include "GameLogic/Module/RA3TrackIncomingWeaponFireBehavior.h"
#include "GameLogic/Module/RA3InvisibilityBehaviorModule.h"
#include "GameLogic/Module/RA3CaptureSpecialAbilityUpdate.h"
#include "GameLogic/Module/RA3ObjectSMCHelper.h"
#include "GameLogic/Module/RA3ObjectDefectionHelper.h"
#include "GameLogic/Module/RA3HordeAIUpdate.h"
#include "GameLogic/Module/RA3SpecialPowerAssistResponseBehavior.h"
#include "GameLogic/Module/RA3PrematureDischargeSpecialPower.h"
#include "GameLogic/Module/RA3SecondaryObjectListenerModule.h"
#include "GameLogic/Module/RA3LoseHealthUpdate.h"
#include "GameLogic/Module/RA3SecondaryDamageTracker.h"
#include "GameLogic/Module/RA3SpiderHoleUpdate.h"
#include "GameLogic/Module/CC3HordeContain.h"
#include "GameLogic/Module/CC3HordeAIUpdate.h"
#include "GameLogic/Module/CC3BuildingBehavior.h"
#include "GameLogic/Module/CC3CaptureSpecialAbilityUpdate.h"
#include "GameLogic/Module/CC3HordeGarrisonContain.h"
#include "GameLogic/Module/RA3SpecialPowerDispatchSpecialPower.h"
#include "GameLogic/Module/RA3HordeDispatchSpecialPower.h"
#include "GameLogic/Module/RA3MoveToPositionAndEvacuateSpecialPower.h"
#include "GameLogic/Module/RA3CreateAndEnterObjectSpecialPower.h"
#include "GameLogic/Module/RA3UnpauseSpecialPowerUpgrade.h"
#include "GameLogic/Module/RA3TransportHelicopterAIUpdate.h"
#include "GameLogic/Module/RA3SupplyTruckAIUpdate.h"
#include "GameLogic/Module/RA3CaptureBehavior.h"
#include "GameLogic/Module/CC3CaptureBehavior.h"
#include "GameLogic/Module/RA3BridgeBuilderBehavior.h"
#include "GameLogic/Module/RA3FindCoverBehavior.h"
#include "GameLogic/Module/CC3FindCoverBehavior.h"
#include "GameLogic/Module/CC3SuppressionUpdate.h"
#include "GameLogic/Module/RA3ShieldBody.h"
#include "GameLogic/Module/CC3ShieldBody.h"
#include "GameLogic/Module/RA3TiberiumCrystalBehavior.h"
#include "GameLogic/Module/CC3TiberiumCrystalBehavior.h"
#include "GameLogic/Module/RA3TiberiumFieldBehavior.h"
#include "GameLogic/Module/CC3TiberiumFieldBehavior.h"
#include "GameLogic/Module/CC3SupplyTruckAIUpdate.h"
#include "GameLogic/Module/CC3DeployStyleAIUpdate.h"
#include "GameLogic/Module/CC3SupplyCenterDockUpdate.h"
#include "GameLogic/Module/CC3UnpauseSpecialPowerUpgrade.h"
#include "GameLogic/Module/CC3SpecialPowerDispatchSpecialPower.h"
#include "GameLogic/Module/CC3HordeDispatchSpecialPowerModule.h"
#include "GameLogic/Module/CC3MoveToPositionAndEvacuateSpecialPower.h"
#include "GameLogic/Module/CC3CreateAndEnterObjectSpecialPower.h"
#include "GameLogic/Module/CC3ActiveBody.h"
#include "GameLogic/Module/CC3ImmortalBody.h"
#include "GameLogic/Module/CC3HighlanderBody.h"
#include "GameLogic/Module/CC3SlowDeathBehavior.h"
#include "GameLogic/Module/CC3FXListBehavior.h"
#include "GameLogic/Module/CC3FireWeaponWhenDeadBehavior.h"
#include "GameLogic/Module/CC3AutoHealBehavior.h"
#include "GameLogic/Module/CC3DestroyDie.h"
#include "GameLogic/Module/CC3CrushDie.h"
#include "GameLogic/Module/CC3CreateObjectDie.h"
#include "GameLogic/Module/CC3StructureCollapseUpdate.h"
#include "GameLogic/Module/CC3GettingBuiltBehavior.h"
#include "GameLogic/Module/CC3LifetimeUpdate.h"
#include "GameLogic/Module/CC3PhysicsBehavior.h"
#include "GameLogic/Module/CC3SquishCollide.h"
#include "GameLogic/Module/CC3AIUpdateInterface.h"
#include "GameLogic/Module/CC3JetAIUpdate.h"
#include "GameLogic/Module/CC3TunnelContain.h"
#include "GameLogic/Module/CC3TemporaryOwnerSpecialPowerModule.h"
#include "GameLogic/Module/CC3StoreObjectsSpecialPower.h"
#include "GameLogic/Module/CC3OCLSpecialPower.h"
#include "GameLogic/Module/CC3OCLMonitorSpecialAbilityUpdate.h"
#include "GameLogic/Module/CC3RadarJamSpecialPower.h"
#include "GameLogic/Module/CC3RadarScanMapSpecialAbilityUpdate.h"
#include "GameLogic/Module/CC3RadarHackSpecialPower.h"
#include "GameLogic/Module/CC3StrafeAreaUpdate.h"
#include "GameLogic/Module/CC3TransportHelicopterAIUpdate.h"
#include "GameLogic/Module/CC3CloneStoredObjectsSpecialPower.h"
#include "GameLogic/Module/RA3TeleportToCasterSpecialPower.h"
#include "GameLogic/Module/CC3TeleportToCasterSpecialPower.h"
#include "GameLogic/Module/CC3CloakModules.h"
#include "GameLogic/Module/CC3ReplaceSelfUpgrade.h"
#include "GameLogic/Module/CC3UpgradeGrantModules.h"
#include "GameLogic/Module/CC3ReturnToDockSpecialPower.h"
#include "GameLogic/Module/CC3CombineSpecialPowerModule.h"
#include "GameLogic/Module/RA3TemporaryOwnerSpecialPower.h"
#include "GameLogic/Module/RA3InactiveBody.h"
#include "GameLogic/Module/RA3SupplyCenterCreate.h"
#include "GameLogic/Module/CC3SupplyCenterCreate.h"
#include "GameLogic/Module/RA3HordeContainers.h"
#include "GameLogic/Module/RA3TemporarilyDefectUpdate.h"
#include "GameLogic/Module/CC3TemporarilyDefectUpdate.h"
#include "GameLogic/Module/CC3DominateEnemySpecialPower.h"
#include "GameLogic/Module/CC3SpawnHordeMemberSpecialPower.h"
#include "GameLogic/Module/CC3SalvagerInfo.h"
#include "GameLogic/Module/CC3TiberiumFieldModBehavior.h"
#include "GameLogic/Module/CC3FloodUpdate.h"
#include "GameLogic/Module/KWMetaGameModules.h"
#include "GameLogic/Module/RA3MinefieldBehavior.h"
#include "GameLogic/Module/CC3MinefieldBehavior.h"
#include "GameLogic/Module/RA3DistributedMoney.h"
#include "GameLogic/Module/CC3DistributedMoney.h"
#include "GameLogic/Module/CC3HordeTransportContain.h"
#include "GameLogic/Module/RadiusDecalUpdate.h"
#include "GameLogic/Module/AutoDepositUpdate.h"
#include "GameLogic/Module/MissileAIUpdate.h"
#include "GameLogic/Module/NeutronMissileUpdate.h"
#include "GameLogic/Module/OCLUpdate.h"
#include "GameLogic/Module/ZHPhysicsBehavior.h"
#ifdef ALLOW_SURRENDER
#include "GameLogic/Module/POWTruckAIUpdate.h"
#endif
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/ProjectileStreamUpdate.h"
#include "GameLogic/Module/ProneUpdate.h"
#include "GameLogic/Module/QueueProductionExitUpdate.h"
#include "GameLogic/Module/RadarUpdate.h"
#include "GameLogic/Module/RepairDockUpdate.h"
#ifdef ALLOW_SURRENDER
#include "GameLogic/Module/PrisonDockUpdate.h"
#endif
#include "GameLogic/Module/RailedTransportDockUpdate.h"
#include "GameLogic/Module/RailedTransportAIUpdate.h"
#include "GameLogic/Module/RailroadGuideAIUpdate.h"
#include "GameLogic/Module/SlavedUpdate.h"
#include "GameLogic/Module/MobMemberSlavedUpdate.h"
#include "GameLogic/Module/SpecialAbilityUpdate.h"
#include "GameLogic/Module/MissileLauncherBuildingUpdate.h"
#include "GameLogic/Module/StealthDetectorUpdate.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/CC3Stealth.h"
#include "GameLogic/Module/SpawnPointProductionExitUpdate.h"
#include "GameLogic/Module/SpawnBehavior.h"
#include "GameLogic/Module/SpyVisionUpdate.h"
#include "GameLogic/Module/StickyBombUpdate.h"
#include "GameLogic/Module/FireOCLAfterWeaponCooldownUpdate.h"
#include "GameLogic/Module/HijackerUpdate.h"
#include "GameLogic/Module/StructureCollapseUpdate.h"
#include "GameLogic/Module/StructureToppleUpdate.h"
#include "GameLogic/Module/SupplyCenterDockUpdate.h"
#include "GameLogic/Module/SupplyCenterProductionExitUpdate.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"
#include "GameLogic/Module/RA3MonitorConditionUpdate.h"
#include "GameLogic/Module/SupplyWarehouseDockUpdate.h"
#include "GameLogic/Module/ToppleUpdate.h"
#include "GameLogic/Module/RA3DestroyDie.h"
#include "GameLogic/Module/RA3CrushDie.h"
#include "GameLogic/Module/RA3CreateObjectDie.h"
#include "GameLogic/Module/RA3FireWeaponWhenDeadBehavior.h"
#include "GameLogic/Module/RA3SlowDeathBehavior.h"
#include "GameLogic/Module/RA3ShipSlowDeathBehavior.h"
#include "GameLogic/Module/RA3AutoHealBehavior.h"
#include "GameLogic/Module/RA3LifetimeUpdate.h"
#include "GameLogic/Module/RA3ToppleUpdate.h"
#include "GameLogic/Module/RA3StealthDetectorUpdate.h"
#include "GameLogic/Module/CC3StealthDetectorUpdate.h"
#include "GameLogic/Module/RA3InvisibilityUpdate.h"
#include "GameLogic/Module/CC3InvisibilityUpdate.h"
#include "GameLogic/Module/RA3KeepObjectDie.h"
#include "GameLogic/Module/CC3KeepObjectDie.h"
#include "GameLogic/Module/RA3InitiateRepairDie.h"
#include "GameLogic/Module/CC3InitiateRepairDie.h"
#include "GameLogic/Module/RA3GatherSlavesUpdate.h"
#include "GameLogic/Module/CC3GatherSlavesUpdate.h"
#include "GameLogic/Module/RA3CompositeStructureInfoModule.h"
#include "GameLogic/Module/CC3CompositeStructureInfoModule.h"
#include "GameLogic/Module/CC3RebuildHoleBehavior.h"
#include "GameLogic/Module/CC3ShroudCrateCollide.h"
#include "GameLogic/Module/CC3BannerCarrierUpgrade.h"
#include "GameLogic/Module/CC3FlammableUpdate.h"
#include "GameLogic/Module/CC3TiberiumThiefSpecialAbilityUpdate.h"
#include "GameLogic/Module/CC3AISpecialPowerUpdate.h"
#include "GameLogic/Module/RA3WallHubBehavior.h"
#include "GameLogic/Module/CC3WallHubBehavior.h"
#include "GameLogic/Module/RA3CombinedInfoModule.h"
#include "GameLogic/Module/CC3CombinedInfoModule.h"
#include "GameLogic/Module/RA3DamageStateList.h"
#include "GameLogic/Module/CC3DamageStateList.h"
#include "GameLogic/Module/RA3PowerUpdate.h"
#include "GameLogic/Module/CC3PowerUpdate.h"
#include "GameLogic/Module/RA3HealContain.h"
#include "GameLogic/Module/CC3HealContain.h"
#include "GameLogic/Module/RA3TunnelTeleportContain.h"
#include "GameLogic/Module/CC3TunnelTeleportContain.h"
#include "GameLogic/Module/RA3TiberiumGrowthModBehavior.h"
#include "GameLogic/Module/CC3TiberiumGrowthModBehavior.h"
#include "GameLogic/Module/RA3AutoDepositUpdate.h"
#include "GameLogic/Module/RA3SuppressionUpdate.h"
#include "GameLogic/Module/TransportAIUpdate.h"
#include "GameLogic/Module/WanderAIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3JetAIUpdate.h"
#include "GameLogic/Module/RA3AnimalAIUpdate.h"
#include "GameLogic/Module/WaveGuideUpdate.h"
#include "GameLogic/Module/WeaponBonusUpdate.h"
#include "GameLogic/Module/WorkerAIUpdate.h"
#include "GameLogic/Module/PowerPlantUpdate.h"
#include "GameLogic/Module/CheckpointUpdate.h"
#include "GameLogic/Module/EMPUpdate.h"

// upgrade includes
#include "GameLogic/Module/ActiveShroudUpgrade.h"
#include "GameLogic/Module/ArmorUpgrade.h"
#include "GameLogic/Module/CommandSetUpgrade.h"
#include "GameLogic/Module/GrantScienceUpgrade.h"
#include "GameLogic/Module/PassengersFireUpgrade.h"
#include "GameLogic/Module/LocomotorSetUpgrade.h"
#include "GameLogic/Module/ObjectCreationUpgrade.h"
#include "GameLogic/Module/RadarUpgrade.h"
#include "GameLogic/Module/PowerPlantUpgrade.h"
#include "GameLogic/Module/ReplaceObjectUpgrade.h"
#include "GameLogic/Module/ModelConditionUpgrade.h"
#include "GameLogic/Module/StatusBitsUpgrade.h"
#include "GameLogic/Module/SubObjectsUpgrade.h"
#include "GameLogic/Module/StealthUpgrade.h"
#include "GameLogic/Module/UnpauseSpecialPowerUpgrade.h"
#include "GameLogic/Module/WeaponBonusUpgrade.h"
#include "GameLogic/Module/WeaponSetUpgrade.h"
#include "GameLogic/Module/CostModifierUpgrade.h"
#include "GameLogic/Module/ExperienceScalarUpgrade.h"
#include "GameLogic/Module/MaxHealthUpgrade.h"

// create includes
#include "GameLogic/Module/LockWeaponCreate.h"
#include "GameLogic/Module/SupplyCenterCreate.h"
#include "GameLogic/Module/SupplyWarehouseCreate.h"
#include "GameLogic/Module/GrantUpgradeCreate.h"
#include "GameLogic/Module/PreorderCreate.h"
#include "GameLogic/Module/SpecialPowerCreate.h"
#include "GameLogic/Module/VeterancyGainCreate.h"

// damage includes
#include "GameLogic/Module/BoneFXDamage.h"
#include "GameLogic/Module/TransitionDamageFX.h"

// collide includes
#include "GameLogic/Module/FireWeaponCollide.h"
#include "GameLogic/Module/SquishCollide.h"

#include "GameLogic/Module/ConvertToCarBombCrateCollide.h"
#include "GameLogic/Module/ConvertToHijackedVehicleCrateCollide.h"
#include "GameLogic/Module/HealCrateCollide.h"
#include "GameLogic/Module/MoneyCrateCollide.h"
#include "GameLogic/Module/SabotageCommandCenterCrateCollide.h"
#include "GameLogic/Module/SabotageFakeBuildingCrateCollide.h"
#include "GameLogic/Module/SabotageInternetCenterCrateCollide.h"
#include "GameLogic/Module/SabotageMilitaryFactoryCrateCollide.h"
#include "GameLogic/Module/SabotagePowerPlantCrateCollide.h"
#include "GameLogic/Module/SabotageSuperweaponCrateCollide.h"
#include "GameLogic/Module/SabotageSupplyCenterCrateCollide.h"
#include "GameLogic/Module/SabotageSupplyDropzoneCrateCollide.h"
#include "GameLogic/Module/SalvageCrateCollide.h"
#include "GameLogic/Module/ShroudCrateCollide.h"
#include "GameLogic/Module/UnitCrateCollide.h"
#include "GameLogic/Module/VeterancyCrateCollide.h"

// body includes
#include "GameLogic/Module/InactiveBody.h"
#include "GameLogic/Module/ActiveBody.h"
#include "GameLogic/Module/HighlanderBody.h"
#include "GameLogic/Module/ImmortalBody.h"
#include "GameLogic/Module/StructureBody.h"
#include "GameLogic/Module/HiveStructureBody.h"
#include "GameLogic/Module/UndeadBody.h"
#include "GameLogic/Module/RA3ActiveBody.h"
#include "GameLogic/Module/RA3PropBody.h"
#include "GameLogic/Module/RA3ManagedActiveBody.h"
#include "GameLogic/Module/RA3ImmortalBody.h"
#include "GameLogic/Module/RA3ManagerBody.h"
#include "GameLogic/Module/RA3ManagedImmortalBody.h"
#include "GameLogic/Module/RA3HighlanderBody.h"
#include "GameLogic/Module/RA3CommandSetUpgrade.h"
#include "GameLogic/Module/RA3ObjectCreationUpgrade.h"
#include "GameLogic/Module/RA3ArmorUpgrade.h"
#include "GameLogic/Module/RA3PowerUpgrade.h"
#include "GameLogic/Module/RA3HealCrateCollide.h"
#include "GameLogic/Module/RA3MoneyCrateCollide.h"
#include "GameLogic/Module/RA3VeterancyCrateCollide.h"
#include "GameLogic/Module/RA3UnitCrateCollide.h"
#include "GameLogic/Module/RA3SalvageCrateCollide.h"

// contain includes
// (none)

// special power modules
#include "GameLogic/Module/CashHackSpecialPower.h"
#include "GameLogic/Module/DefectorSpecialPower.h"
#ifdef ALLOW_DEMORALIZE
#include "GameLogic/Module/DemoralizeSpecialPower.h"
#endif
#include "GameLogic/Module/OCLSpecialPower.h"
#include "GameLogic/Module/SpecialAbility.h"
#include "GameLogic/Module/SpyVisionSpecialPower.h"
#include "GameLogic/Module/CashBountyPower.h"
#include "GameLogic/Module/CleanupAreaPower.h"
#include "GameLogic/Module/FireWeaponPower.h"

// destroy includes
// (none)

// client update includes
#include "GameClient/Module/AnimatedParticleSysBoneClientUpdate.h"
#include "GameClient/Module/SwayClientUpdate.h"
#include "GameClient/Module/RA3AnimationSoundClientBehavior.h"
#include "GameClient/Module/RA3EvaAnnounceClientCreate.h"
#include "GameClient/Module/RA3EvaAnnounceSpecialPowerReadyClientUpdate.h"
#include "GameClient/Module/RA3LargeGroupAudioClientUpdate.h"
#include "GameClient/Module/RA3ModelConditionAudioLoopClientBehavior.h"
#include "GameClient/Module/RA3ModelConditionEvaEventSelectorClientBehavior.h"
#include "GameClient/Module/RA3ModelConditionSoundSelectorClientBehavior.h"
#include "GameClient/Module/RA3SoundSelectorClientUpdate.h"
#include "GameClient/Module/RA3UpgradeSoundSelectorClientBehavior.h"
#include "GameClient/Module/BeaconClientUpdate.h"

// PUBLIC DATA ////////////////////////////////////////////////////////////////////////////////////
ModuleFactory *TheModuleFactory = nullptr;  ///< the module factory singleton

// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////////////////////////


//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
ModuleFactory::ModuleFactory()
{
	m_moduleTemplateMap.clear();
	m_moduleDataList.clear();

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
ModuleFactory::~ModuleFactory()
{
	m_moduleTemplateMap.clear();

	for (ModuleDataList::iterator i = m_moduleDataList.begin(); i != m_moduleDataList.end(); ++i)
	{
		const ModuleData* data = *i;
		delete data;
	}
	m_moduleDataList.clear();

}

//-------------------------------------------------------------------------------------------------
/** Initialize the module factory.  Any class that needs to be attached
	* to objects or drawables as modules needs to add a template
	* for that class here */
//-------------------------------------------------------------------------------------------------
void ModuleFactory::init()
{

	// behavior modules
	addModule( AutoHealBehavior );
	addModule( GrantStealthBehavior );
	addModule( NeutronBlastBehavior );
	addModule( BridgeBehavior );
	addModule( BridgeScaffoldBehavior );
	addModule( BridgeTowerBehavior );
	addModule( CountermeasuresBehavior );
	addModule( DumbProjectileBehavior );
	addModuleInternal( ZHPhysicsBehavior::friend_newModuleInstance, ZHPhysicsBehavior::friend_newModuleData,
		ZHPhysicsBehavior::getModuleType(), AsciiString( "PhysicsBehavior" ), ZHPhysicsBehavior::getInterfaceMask() );
	addModule( InstantDeathBehavior );
	addModule( SlowDeathBehavior );
	addModule( HelicopterSlowDeathBehavior );
	addModule( NeutronMissileSlowDeathBehavior );
	addModule( CaveContain );
	addModule( OpenContain );
	addModule( OverchargeBehavior );
	addModule( HealContain );
	addModule( GarrisonContain );
	addModule( InternetHackContain );
	addModule( TransportContain );
	addModule( RiderChangeContain );
	addModule( RailedTransportContain );
	addModule( MobNexusContain );
	addModule( TunnelContain );
	addModule( OverlordContain );
	addModule( HelixContain );
	addModule( ParachuteContain );
#ifdef ALLOW_SURRENDER
	addModule( POWTruckBehavior );
	addModule( PrisonBehavior );
	addModule( PropagandaCenterBehavior );
#endif
	addModule( PropagandaTowerBehavior );
	addModule( BunkerBusterBehavior );
	addModule( FireWeaponWhenDamagedBehavior );
	addModule( FireWeaponWhenDeadBehavior );
	addModule( GenerateMinefieldBehavior );
	addModule( ParkingPlaceBehavior );
	addModule( FlightDeckBehavior );
	addModule( PoisonedBehavior );
	addModule( RebuildHoleBehavior );
	addModule( SupplyWarehouseCripplingBehavior );
	addModule( TechBuildingBehavior );
	addModule( MinefieldBehavior );
	addModule( BattleBusSlowDeathBehavior );
	addModule( JetSlowDeathBehavior );
	addModule( RailroadBehavior );
	addModule( SpawnBehavior );
	addModule( RA3OreMinerBehavior );

	// die modules
	addModule( DestroyDie );
	addModule( FXListDie );
	addModule( CrushDie );
	addModule( DamDie );
	addModule( CreateCrateDie );
	addModule( CreateObjectDie );
	addModule( EjectPilotDie );
	addModule( SpecialPowerCompletionDie );
	addModule( RebuildHoleExposeDie );
	addModule( UpgradeDie );
	addModule( KeepObjectDie );

	// update modules
	addModule( AssistedTargetingUpdate );
	addModule( AutoFindHealingUpdate );
	addModule( BaseRegenerateUpdate );
	addModule( StealthDetectorUpdate );
	addModule( StealthUpdate );
	addModule( CC3StealthUpdateOld );
	addModule( DeletionUpdate );
	addModule( SmartBombTargetHomingUpdate );
	addModule( DynamicShroudClearingRangeUpdate );
	addModule( DeployStyleAIUpdate );
	addModule( AssaultTransportAIUpdate );
	addModule( HordeUpdate );
	addModule( ToppleUpdate );
	addModule( EnemyNearUpdate );
	addModule( LifetimeUpdate );
	addModule( RadiusDecalUpdate );
	addModule( EMPUpdate );
  addModule( LeafletDropBehavior );
	addModule( AutoDepositUpdate );
	addModule( WeaponBonusUpdate );
	addModule( MissileAIUpdate );
	addModule( NeutronMissileUpdate );
	addModule( FireSpreadUpdate );
	addModule( FireWeaponUpdate );
	addModule( FlammableUpdate );
	addModule( FloatUpdate );
	addModule( TensileFormationUpdate );
	addModule( HeightDieUpdate );
	addModule( ChinookAIUpdate );
	addModule( JetAIUpdate );
	addModuleInternal( ZHAIUpdateInterface::friend_newModuleInstance, ZHAIUpdateInterface::friend_newModuleData, ZHAIUpdateInterface::getModuleType(),
		AsciiString( "AIUpdateInterface" ), ZHAIUpdateInterface::getInterfaceMask() );
	addModule( SupplyTruckAIUpdate );
	addModule( DeliverPayloadAIUpdate );
	addModule( HackInternetAIUpdate );
	addModule( DynamicGeometryInfoUpdate );
	addModule( FirestormDynamicGeometryInfoUpdate );
	addModule( LaserUpdate );
	addModule( PointDefenseLaserUpdate );
	addModule( CleanupHazardUpdate );
	addModule( CommandButtonHuntUpdate );
	addModule( PilotFindVehicleUpdate );
	addModule( DemoTrapUpdate );
	addModule( ParticleUplinkCannonUpdate );
	addModule( SpectreGunshipUpdate );
	addModule( SpectreGunshipDeploymentUpdate );
	addModule( BaikonurLaunchPower );
	addModule( BattlePlanUpdate );
	addModule( ProjectileStreamUpdate );
	addModule( QueueProductionExitUpdate );
	addModule( RepairDockUpdate );
#ifdef ALLOW_SURRENDER
	addModule( PrisonDockUpdate );
#endif
	addModule( RailedTransportDockUpdate );
	addModule( DefaultProductionExitUpdate );
	addModule( SpawnPointProductionExitUpdate );
	addModule( SpyVisionUpdate );
	addModule( SlavedUpdate );
	addModule( MobMemberSlavedUpdate );
	addModule( OCLUpdate );
	addModule( SpecialAbilityUpdate );
	addModule( MissileLauncherBuildingUpdate );
	addModule( SupplyCenterProductionExitUpdate );
	addModule( SupplyCenterDockUpdate );
	addModule( SupplyWarehouseDockUpdate );
	addModule( DozerAIUpdate );
#ifdef ALLOW_SURRENDER
	addModule( POWTruckAIUpdate );
#endif
	addModule( RailedTransportAIUpdate );
	addModule( ProductionUpdate );
	addModule( ProneUpdate );
	addModule( StickyBombUpdate );
	addModule( FireOCLAfterWeaponCooldownUpdate );
	addModule( HijackerUpdate );
	addModule( StructureToppleUpdate );
	addModule( StructureCollapseUpdate );
	addModule( BoneFXUpdate );
	addModule( RadarUpdate );
	addModule( AnimationSteeringUpdate );
	addModule( TransportAIUpdate );
	addModule( WanderAIUpdate );
	addModule( WaveGuideUpdate );
	addModule( WorkerAIUpdate );
	addModule( PowerPlantUpdate );
	addModule( CheckpointUpdate );

	// upgrade modules
	addModule( CostModifierUpgrade );
	addModule( ActiveShroudUpgrade );
	addModule( ArmorUpgrade );
	addModule( CommandSetUpgrade );
	addModule( GrantScienceUpgrade );
	addModule( PassengersFireUpgrade );
	addModule( StatusBitsUpgrade );
	addModule( SubObjectsUpgrade );
	addModule( StealthUpgrade );
	addModule( RadarUpgrade );
	addModule( PowerPlantUpgrade );
	addModule( LocomotorSetUpgrade );
	addModule( ObjectCreationUpgrade );
	addModule( ReplaceObjectUpgrade );
	addModule( ModelConditionUpgrade );
	addModule( UnpauseSpecialPowerUpgrade );
	addModule( WeaponBonusUpgrade );
	addModule( WeaponSetUpgrade );
	addModule( WeaponBonusUpgrade );
	addModule( ExperienceScalarUpgrade );
	addModule( MaxHealthUpgrade );

	// create modules
	addModule( LockWeaponCreate );
	addModule( PreorderCreate );
	addModule( SupplyCenterCreate );
	addModule( SupplyWarehouseCreate );
	addModule( SpecialPowerCreate );
	addModule( GrantUpgradeCreate );
	addModule( VeterancyGainCreate );

	// damage modules
	addModule( BoneFXDamage );
	addModule( TransitionDamageFX );

	// collide modules
	addModule( FireWeaponCollide );
	addModule( SquishCollide );

	addModule( HealCrateCollide );
	addModule( MoneyCrateCollide );
	addModule( ShroudCrateCollide );
	addModule( UnitCrateCollide );
	addModule( VeterancyCrateCollide );
	addModule( ConvertToCarBombCrateCollide );
	addModule( ConvertToHijackedVehicleCrateCollide );
	addModule( SabotageCommandCenterCrateCollide );
	addModule( SabotageFakeBuildingCrateCollide );
	addModule( SabotageInternetCenterCrateCollide );
	addModule( SabotageMilitaryFactoryCrateCollide );
	addModule( SabotagePowerPlantCrateCollide );
	addModule( SabotageSuperweaponCrateCollide );
	addModule( SabotageSupplyCenterCrateCollide );
	addModule( SabotageSupplyDropzoneCrateCollide );
	addModule( SalvageCrateCollide );

	// body modules
	addModule( InactiveBody );
	addModule( ActiveBody );
	addModule( HighlanderBody );
	addModule( ImmortalBody );
	addModule( StructureBody );
	addModule( HiveStructureBody );
	addModule( UndeadBody );
	addModule( RA3ActiveBody );
	addModule( RA3PropBody );
	addModule( RA3ManagedActiveBody );
	addModule( RA3ImmortalBody );
	addModule( RA3ManagerBody );
	addModule( RA3ManagedImmortalBody );
	addModule( RA3HighlanderBody );

	// contain modules
	// (none)

	// special power modules
	addModule( CashHackSpecialPower );
	addModule( DefectorSpecialPower );
#ifdef ALLOW_DEMORALIZE
	addModule( DemoralizeSpecialPower );
#endif
	addModule( OCLSpecialPower );
	addModule( FireWeaponPower );
	addModule( SpecialAbility );
	addModule( SpyVisionSpecialPower );
	addModule( CashBountyPower );
	addModule( CleanupAreaPower );

	// destroy modules
	// (none)

	// client update modules
	addModule( AnimatedParticleSysBoneClientUpdate );
	addModule( SwayClientUpdate );
	addModule( RA3ModelConditionAudioLoopClientBehavior );
	addModule( RA3SoundSelectorClientUpdate );
	addModule( BeaconClientUpdate );

	// Red Alert 3 (after the rest: the name keys of the modules above stay as they were)
	addModule( RA3WeaponScatterEffectUpdate );
	addModule( RA3LaserScatterUpdate );
	addModule( RA3FireWeaponUpdate );
	addModule( SageAttributeModifierPool );
	addModule( RA3LevelUpUpgrade );
	addModule( RA3AttributeModifierUpgrade );
	addModule( RA3StatusBitsUpgrade );
	addModule( RA3TechUpgrade );
	addModule( RA3TechUpgradeReceiver );
	addModule( RA3DieOnProducerDeath );
	addModule( RA3SlavedUpdate );
	addModule( RA3SpawnedSlaveUpdate );
	addModule( RA3BombardAreaUpdate );
	addModule( RA3SuckUpObjectsUpdate );
	addModule( RA3SqueezeFlingUpdate );
	addModule( RA3DestroyObjectsUpdate );
	addModule( RA3ParabolicCurveUpdate );
	addModule( RA3StrafeAreaUpdate );
	addModule( RA3StoreObjectsSpecialPower );
	addModule( RA3TeleportStoredObjectsSpecialPower );
	addModule( RA3TeleportStoredObjectsUpdate );
	addModule( RA3AttributeModifierAuraUpdate );
	addModule( RA3GatherEjectUpdate );
	addModule( RA3EncloseUpdate );
	addModule( RA3SlaveWatcher );
	addModule( RA3PassiveAreaEffect );
	addModule( RA3StancesBehavior );
	addModule( CC3ConstructionQueue );
	addModule( RA3StructureUnpackUpdate );
	addModule( RA3UnitUnpackUpdate );
	addModule( RA3StructureSellUpdate );
	addModule( RA3RepairUpdate );
	addModule( RA3WallPiece );
	addModule( RA3BuildingDestruction );
	addModule( RA3WeaponSetUpdate );
	addModule( RA3CrateCollide );
	addModule( RA3RandomCrateCollide );
	addModule( RA3SubObjectsUpgrade );
	addModule( RA3ModelConditionUpgrade );
	addModule( RA3FXListBehavior );
	addModule( RA3SquishCollide );
	addModule( RA3EngineerContain );
	addModule( RA3InfiltratorContain );
	addModule( RA3ToggleAbilityUpdate );
	addModule( RA3SpecialAbilityUpdate );
	addModule( RA3WeaponFireSpecialAbilityUpdate );
	addModule( RA3ReplaceSelfSpecialAbility );
	addModule( RA3ProjectileReplaceSelfSpecialAbility );
	addModule( RA3AssembleStructureSpecialAbilityUpdate );
	addModule( RA3DominateEnemySpecialPower );
	addModule( RA3BeamSpecialAbilityUpdate );
	addModule( RA3ChargeWeaponUpdate );
	addModule( RA3InvalidTargetsDeathUpdate );
	addModule( RA3OCLMonitorUpdate );
	addModule( RA3HitReactionBehavior );
	addModule( RA3AimWeaponBehavior );
	addModule( RA3EmotionTrackerUpdate );
	addModule( RA3AttackAssistResponseBehavior );
	addModule( RA3NotifyWhenAttackingBehavior );
	addModule( RA3MovementSpecialPower );
	addModule( RA3AttachUpdate );
	addModule( RA3MoneyGainAttachUpdate );
	addModule( RA3EjectPassengersUpdate );
	addModule( RA3StoreCurrentStateUpdate );
	addModule( RA3ReconstituteStateSpecialAbility );
	addModule( RA3LiftObjectUpdate );
	addModule( RA3BezierProjectileUpdate );
	addModule( RA3ProjectileUpdate );
	addModule( RA3PhysicsBehavior );
	addModule( RA3GrapplingHookUpdate );
	addModule( RA3SpecialDisguiseUpdate );
	addModule( RA3QueueDockBehavior );
	addModule( RA3OreNodeBehavior );
	addModule( RA3AssistedPlacementBehavior );
	addModule( RA3AssistedPlacementInfoBehavior );
	addModule( RA3InvisibilityBroadcastUpdate );
	addModule( RA3LinearDamageUpdate );
	addModule( RA3CircularDamageUpdate );
	addModule( RA3LaserStateModule );
	addModule( RA3SweepingLaserStateModule );
	addModule( RA3ConvergingLaserStateModule );
	addModule( RA3StreamStateModule );
	addModule( RA3DamageSphereUpdate );
	addModule( RA3ShieldSphereUpdate );
	addModule( RA3YurikoShieldSphereUpdate );
	addModule( RA3FireWeaponCollide );
	addModule( RA3MagneticEffectUpdate );
	addModule( RA3PrematureDischargeSpecialPower );
	addModule( RA3SecondaryObjectListenerModule );
	addModule( RA3LoseHealthUpdate );
	addModule( RA3SecondaryDamageTracker );
	addModule( RA3SpiderHoleUpdate );
	addModule( RA3MonitorSpecialPowerTimerUpdate );
	addModule( RA3EvaAnnounceClientCreate );
	addModule( RA3EvaAnnounceSpecialPowerReadyClientUpdate );
	addModule( RA3LargeGroupAudioClientUpdate );
	addModule( RA3ModelConditionSoundSelectorClientBehavior );
	addModule( RA3UpgradeSoundSelectorClientBehavior );
	addModule( RA3ModelConditionEvaEventSelectorClientBehavior );
	addModule( RA3AnimationSoundClientBehavior );
	addModule( RA3RadarBehavior );
	addModule( RA3CaptureAndGiveUpgrade );
	addModule( RA3LineSegmentDamageUpdate );

	// Command & Conquer 3, Kane's Wrath (multi-game 1.3; after the rest, as the Red Alert 3 ones)
	addModule( CC3HordeContain );
	addModule( CC3HordeMemberUpdate );
	addModule( CC3HordeTransportContain );
	addModule( CC3HordeGarrisonContain );
	(void)makeDecoratedNameKey( "CC3DispatchSpecialPower", MODULETYPE_BEHAVIOR );
	(void)makeDecoratedNameKey( "CC3HordeDispatchSpecialPower", MODULETYPE_BEHAVIOR );
	addModule( CC3CaptureBehavior );
	addModule( RA3BridgeBuilderBehavior );
	addModule( CC3SuppressionUpdate );
	addModule( CC3FindCoverBehavior );
	addModule( CC3ShieldBody );
	addModule( CC3TiberiumCrystalBehavior );
	addModule( CC3TiberiumFieldBehavior );
	addModule( CC3SupplyTruckAIUpdate );
	addModule( RA3DeployStyleAIUpdate );
	addModule( CC3DeployStyleAIUpdate );
	addModule( CC3SupplyCenterDockUpdate );
	addModule( CC3UnpauseSpecialPowerUpgrade );
	addModule( CC3SpecialPowerDispatchSpecialPower );
	addModule( CC3HordeDispatchSpecialPowerModule );
	addModule( CC3MoveToPositionAndEvacuateSpecialPower );
	addModule( CC3CreateAndEnterObjectSpecialPower );
	addModule( CC3ActiveBody );
	addModule( CC3ImmortalBody );
	addModule( CC3HighlanderBody );
	addModule( CC3SlowDeathBehavior );
	addModule( CC3FXListBehavior );
	addModule( CC3FireWeaponWhenDeadBehavior );
	addModule( CC3AutoHealBehavior );
	addModule( CC3DestroyDie );
	addModule( CC3CrushDie );
	addModule( CC3CreateObjectDie );
	addModule( CC3LifetimeUpdate );
	addModule( CC3PhysicsBehavior );
	addModule( CC3SquishCollide );
	addModule( CC3AIUpdateInterface );
	addModule( CC3JetAIUpdate );
	addModule( CC3ShieldBodyUpdate );
	(void)makeDecoratedNameKey( "CC3FlyOffAfterUnloadUpdate", MODULETYPE_BEHAVIOR );
	addModule( CC3TunnelContain );
	(void)makeDecoratedNameKey( "CC3TemporaryOwnerSpecialPower", MODULETYPE_BEHAVIOR );
	addModule( CC3TemporaryOwnerSpecialPowerModule );
	addModule( CC3StoreObjectsSpecialPower );
	addModule( CC3OCLSpecialPower );
	addModule( RA3OCLMonitorSpecialAbilityUpdate );
	addModule( CC3OCLMonitorSpecialAbilityUpdate );
	addModule( RA3RadarJamSpecialPower );
	addModule( CC3RadarJamSpecialPower );
	addModule( RA3RadarScanMapSpecialAbilityUpdate );
	addModule( CC3RadarScanMapSpecialAbilityUpdate );
	addModule( RA3RadarHackSpecialPower );
	addModule( CC3RadarHackSpecialPower );
	addModule( CC3StrafeAreaUpdate );
	addModule( CC3TransportHelicopterAIUpdate );
	addModule( RA3CloneStoredObjectsSpecialPower );
	addModule( CC3CloneStoredObjectsSpecialPower );
	addModule( RA3TeleportToCasterSpecialPower );
	addModule( CC3TeleportToCasterSpecialPower );
	addModule( RA3GrantUpgradeAreaSpecialPower );
	addModule( CC3GrantUpgradeAreaSpecialPower );
	addModule( CC3StealthUpgrade );
	addModule( RA3ReplaceSelfUpgrade );
	addModule( RA3GiveOrRestoreUpgradeSpecialPower );
	addModule( CC3ReplaceSelfUpgrade );
	addModule( CC3GiveOrRestoreUpgradeSpecialPower );
	addModule( RA3GrantUpgradeCreate );
	addModule( RA3UpgradeDie );
	addModule( RA3RemoveUpgradeUpgrade );
	addModule( RA3ReturnToDockSpecialPower );
	addModule( CC3GrantUpgradeCreate );
	addModule( CC3UpgradeDie );
	addModule( CC3RemoveUpgradeUpgrade );
	addModule( CC3ReturnToDockSpecialPower );
	addModule( RA3CombineSpecialPower );
	addModule( RA3UncombineSpecialPower );
	addModule( CC3CombineSpecialPowerModule );
	addModule( CC3UncombineSpecialPowerModule );
	addModule( RA3TemporaryOwnerSpecialPower );
	(void)makeDecoratedNameKey( "CC3TiberiumField", MODULETYPE_BEHAVIOR );
	addModule( CC3DistributedMoney );
	// OpenCNC (rules 4, E82 11-29, MT-9) Red Alert 3's MonitorConditionUpdate (the Japanese miners' ore dump:
	// SupplyTruckAIUpdate.h); last, so that the others' name keys stay
	addModule( RA3MonitorConditionUpdate );
	// OpenCNC (rules 4, E212 12-08, 9-5 STRAFE_CHOOSER) Red Alert 3's StrafeAreaTargetChooser (RA3PlayerPowers.h); last, so that the
	// others' name keys stay
	addModule( RA3StrafeChooser );
	// OpenCNC (rules 4, E215 12-08, 9-2b ASSIGN_SLAVES) Red Alert 3's AssignSlavesTargetObjectSpecialPower (RA3AttachUpdate.h); last, so that
	// the others' name keys stay
	addModule( RA3AssignSlavesPower );
	// OpenCNC (rules 4, E216 12-08, 9-3 SLAUGHTER) Red Alert 3's SlaughterHordeContain with the EngineerContain (RA3EngineerContain.h); last,
	// so that the others' name keys stay
	addModule( RA3SlaughterHordeContain );
	// OpenCNC (rules 4, RAU AI/FSM audit P2): appended last so all earlier module NameKeyTypes remain unchanged
	addModule( RA3AnimalAIUpdate );
	addModule( RA3RunOffMapBehavior );
	addModule( RA3SetLocomotorSpeedUpdate );
	// OpenCNC (RA3 & Uprising Behaviors Audit Part 5): appended strictly last so all earlier module NameKeyTypes remain unchanged
	addModule( RA3AddToLiftSpecialPower );
	addModule( RA3FlingStoredSpecialPower );
	addModule( RA3LureObjectsUpdate );
	addModule( RA3AddToLureSpecialPower );
	addModule( RA3ReactionFXOnDamage );
	addModule( RA3GateOpenAndCloseBehavior );
	addModule( RA3EnableDynamicsCollide );
	addModule( RA3DamageDynamicsCollide );
	addModule( RA3AudioDynamicsCollide );
	addModule( RA3AttributeCrateCollide );
	addModule( RA3SpawnCrateUpdate );
	addModule( RA3DistributeEnergyBehavior );
	addModule( RA3EnergyDisablingBehavior );
	addModule( RA3SelectiveVisibilityBehavior );
	addModule( RA3UnitVisionBehavior );
	addModule( RA3AudioLoopUpgrade );
	addModule( RA3ActivatePowerOnCreate );
	addModule( RA3SpecialPowerModule );
	addModule( RA3ActivateModuleSpecialPower );
	addModule( RA3ReturnToProducerSpecialPower );
	addModule( RA3RecallUnitsSpecialPower );
	addModule( RA3OCLSpecialPower );
	addModule( RA3DestroyDie );
	addModule( RA3CrushDie );
	addModule( RA3CreateObjectDie );
	addModule( RA3FireWeaponWhenDeadBehavior );
	addModule( RA3SlowDeathBehavior );
	addModule( RA3ShipSlowDeathBehavior );
	addModule( RA3AutoHealBehavior );
	addModule( RA3LifetimeUpdate );
	addModule( RA3ToppleUpdate );
	addModule( RA3StealthDetectorUpdate );
	addModule( CC3StealthDetectorUpdate );
	addModule( RA3InvisibilityUpdate );
	addModule( CC3InvisibilityUpdate );
	addModule( CC3StructureCollapseUpdate );
	addModule( CC3GettingBuiltBehavior );
	addModule( RA3KeepObjectDie );
	addModule( CC3KeepObjectDie );
	addModule( RA3InitiateRepairDie );
	addModule( CC3InitiateRepairDie );
	addModule( RA3GatherSlavesUpdate );
	addModule( CC3GatherSlavesUpdate );
	addModule( RA3CompositeStructureInfoModule );
	addModule( CC3CompositeStructureInfoModule );
	addModule( CC3RebuildHoleBehavior );
	addModule( RA3AutoDepositUpdate );
	addModule( RA3SuppressionUpdate );
	addModule( RA3CommandSetUpgrade );
	addModule( RA3ObjectCreationUpgrade );
	addModule( RA3ArmorUpgrade );
	addModule( RA3PowerUpgrade );
	addModule( RA3HealCrateCollide );
	addModule( RA3MoneyCrateCollide );
	addModule( RA3VeterancyCrateCollide );
	addModule( RA3UnitCrateCollide );
	addModule( RA3SalvageCrateCollide );
	addModule( RA3OpenContain );
	addModule( RA3TransportContain );
	addModule( RA3GarrisonContain );
	addModule( RA3ContestableGarrisonContain );
	addModule( RA3HordeContain );
	addModule( RA3ProductionUpdate );
	addModule( RA3QueueProductionExitUpdate );
	addModule( RA3ParkingPlaceBehavior );
	addModule( RA3SpawnBehavior );
	addModule( RA3AIUpdateInterface );
	addModule( RA3JetAIUpdate );
	addModule( RA3FreefallUpdate );
	addModule( RA3HeightDieUpdate );
	addModule( RA3StoreTemplateIDBehavior );
	addModule( RA3ReplaceDrawModuleBehavior );
	addModule( RA3StructurePlacementBehavior );
	addModule( RA3SwitchLocomotorUpdate );
	addModule( RA3TimedOpacityUpdate );
	addModule( RA3PlayerUpgradeSpecialPower );
	addModule( RA3GiveProductionBonusSpecialPower );
	addModule( RA3DynamicsUpdate );
	addModule( RA3PlayerPowerManagerBehavior );
	addModule( RA3LUAEventListBehavior );
	addModule( RA3BuildingBehavior );
	addModule( RA3SubStructureBehavior );
	addModule( RA3SubStructureStorageBehavior );
	addModule( RA3ProductionUpdateInfo );
	addModule( RA3TrackDamage );
	addModule( RA3TrackIncomingWeaponFireBehavior );
	addModule( RA3InvisibilityBehaviorModule );
	addModule( RA3CaptureSpecialAbilityUpdate );
	addModule( RA3ObjectSMCHelper );
	addModule( RA3ObjectDefectionHelper );
	addModule( RA3HordeAIUpdate );
	addModule( RA3SpecialPowerAssistResponseBehavior );
	addModule( RA3InactiveBody );
	addModule( RA3SupplyCenterCreate );
	addModule( CC3SupplyCenterCreate );
	addModule( RA3MinefieldBehavior );
	addModule( CC3MinefieldBehavior );
	addModule( RA3HordeTransportContain );
	addModule( RA3HordeGarrisonContain );
	addModule( RA3TunnelContain );
	addModule( CC3ShroudCrateCollide );
	addModule( CC3BannerCarrierUpgrade );
	addModule( CC3FlammableUpdate );
	addModule( CC3TiberiumThiefSpecialAbilityUpdate );
	addModule( CC3AISpecialPowerUpdate );
	addModule( RA3WallHubBehavior );
	addModule( CC3WallHubBehavior );
	addModule( RA3CombinedInfoModule );
	addModule( CC3CombinedInfoModule );
	addModule( RA3DamageStateList );
	addModule( CC3DamageStateList );
	addModule( RA3PowerUpdate );
	addModule( CC3PowerUpdate );
	addModule( RA3HealContain );
	addModule( CC3HealContain );
	addModule( RA3TunnelTeleportContain );
	addModule( CC3TunnelTeleportContain );
	addModule( RA3TiberiumGrowthModBehavior );
	addModule( CC3TiberiumGrowthModBehavior );
	addModule( RA3ClusterBombUpdate );
	addModule( CC3ClusterBombUpdate );
	addModule( RA3RandomModelCondition );
	addModule( CC3RandomModelCondition );
	addModule( RA3WanderAIUpdate );
	addModule( CC3WanderAIUpdate );
	addModule( RA3LocomotorSetUpgrade );
	addModule( CC3LocomotorSetUpgrade );
	addModule( RA3StorePurchasedUpgradeBehavior );
	addModule( CC3StorePurchasedUpgradeBehavior );
	addModule( RA3AreaRestrictSpecialPowerBehavior );
	addModule( CC3AreaRestrictSpecialPowerBehavior );
	addModule( RA3RestrictSpecialPowerBehavior );
	addModule( CC3RestrictSpecialPowerBehavior );
	addModule( RA3HelicopterSlowDeathBehavior );
	addModule( CC3HelicopterSlowDeathBehavior );
	addModule( RA3SwitchLocomotorsSpecialAbilityUpdate );
	addModule( CC3SwitchLocomotorsSpecialAbilityUpdate );
	addModule( RA3BeamTargetBehavior );
	addModule( CC3BeamTargetBehavior );
	addModule( CC3LargeGroupAudioUpdate );
	addModule( CC3ArmorUpgrade );
	addModule( CC3AudioLoopUpgrade );
	addModule( CC3ToppleUpdate );
	addModule( CC3AnimalAIUpdate );
	addModule( CC3SpawnCrateUpdate );
	addModule( CC3CrateCollide );
	addModule( CC3HealCrateCollide );
	addModule( CC3MoneyCrateCollide );
	addModule( CC3VeterancyCrateCollide );
	addModule( CC3UnitCrateCollide );
	addModule( CC3SalvageCrateCollide );
	addModule( CC3AttributeCrateCollide );
	addModule( CC3RandomCrateCollide );
	addModule( RA3CaptureBehavior );
	addModule( RA3FindCoverBehavior );
	addModule( RA3ShieldBody );
	addModule( RA3ShieldBodyUpdate );
	addModule( RA3DistributedMoney );
	addModule( RA3TiberiumCrystalBehavior );
	addModule( RA3TiberiumFieldBehavior );
	addModule( RA3HordeMemberUpdate );
	addModule( CC3HordeAIUpdate );
	addModule( CC3BuildingBehavior );
	addModule( CC3CaptureSpecialAbilityUpdate );
	addModule( RA3StealthUpgrade );
	addModule( RA3SpecialPowerDispatchSpecialPower );
	addModule( RA3HordeDispatchSpecialPower );
	addModule( RA3MoveToPositionAndEvacuateSpecialPower );
	addModule( RA3CreateAndEnterObjectSpecialPower );
	addModule( RA3UnpauseSpecialPowerUpgrade );
	addModule( RA3TransportHelicopterAIUpdate );
	addModule( RA3SupplyTruckAIUpdate );
	addModule( RA3TemporarilyDefectUpdate );
	addModule( CC3TemporarilyDefectUpdate );
	addModule( CC3DominateEnemySpecialPower );
	addModule( CC3SpawnHordeMemberSpecialPower );
	addModule( CC3SalvagerInfo );
	addModule( CC3TiberiumFieldModBehavior );
	addModule( CC3FloodUpdate );
	addModule( KWMetaBaseBody );
	addModule( KWMetaCityBody );
	addModule( KWMetaSFBody );
	addModule( KWMetaTiberiumBody );
	addModule( KWMetaICMUMOBody );
	addModule( KWMetaGameLifetimeUpdate );
	addModule( KWMetaGameStratButtonInfo );
	addModule( KWMetaUpgradeAuraBehavior );
	addModule( KWMetaSpecialAbilityUpdate );
	addModule( KWMetaGameAIUpdate );

}

//-------------------------------------------------------------------------------------------------
Int ModuleFactory::findModuleInterfaceMask(const AsciiString& name, ModuleType type)
{
	if (name.isEmpty())
		return 0;

	const ModuleTemplate* moduleTemplate = findModuleTemplate(name, type);
	if (moduleTemplate)
	{
		return moduleTemplate->m_whichInterfaces;
	}

	return 0;
}

//-------------------------------------------------------------------------------------------------
ModuleData* ModuleFactory::newModuleDataFromINI(INI* ini, const AsciiString& name, ModuleType type,
																								const AsciiString& moduleTag)
{
	if (name.isEmpty())
		return nullptr;

	const ModuleTemplate* moduleTemplate = findModuleTemplate(name, type);
	if (moduleTemplate)
	{
		ModuleData* md = (*moduleTemplate->m_createDataProc)(ini);
		md->setModuleTagNameKey( NAMEKEY( moduleTag ) );
		m_moduleDataList.push_back(md);
		return md;
	}

	return nullptr;
}

// PRIVATE FUNCTIONS //////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
/*static*/ NameKeyType ModuleFactory::makeDecoratedNameKey(const AsciiString& name, ModuleType type)
{
	char tmp[256];
	tmp[0] = '0' + (int)type;
	strcpy(&tmp[1], name.str());
	return TheNameKeyGenerator->nameToKey(tmp);
}

//-------------------------------------------------------------------------------------------------
const ModuleFactory::ModuleTemplate* ModuleFactory::findModuleTemplate(const AsciiString& name, ModuleType type)
{
	NameKeyType namekey = makeDecoratedNameKey(name, type);

  ModuleTemplateMap::const_iterator it = m_moduleTemplateMap.find(namekey);
  if (it == m_moduleTemplateMap.end())
	{
		DEBUG_CRASH(( "Module name '%s' not found", name.str() ));
		return nullptr;
	}
	else
	{
		return &(*it).second;
	}
}

//-------------------------------------------------------------------------------------------------
/** Allocate a new acton class instance given the name */
//-------------------------------------------------------------------------------------------------
Module *ModuleFactory::newModule( Thing *thing, const AsciiString& name, const ModuleData* moduleData, ModuleType type )
{
	// sanity
	if( name.isEmpty() )
	{
		DEBUG_CRASH(("attempting to create module with empty name"));
		return nullptr;
	}
	const ModuleTemplate* mt = findModuleTemplate(name, type);
	if (mt)
	{
		Module* mod = (*mt->m_createProc)( thing, moduleData );

#ifdef DEBUG_CRASHING
		if (type == MODULETYPE_BEHAVIOR)
		{
			BehaviorModule* bm = (BehaviorModule*)mod;

			DEBUG_ASSERTCRASH(
				((mt->m_whichInterfaces & (MODULEINTERFACE_BODY)) != 0) == (bm->getBody() != nullptr),
				("getInterfaceMask bad for MODULE_BODY (%s)",name.str()));
			DEBUG_ASSERTCRASH(
				((mt->m_whichInterfaces & (MODULEINTERFACE_COLLIDE)) != 0) == (bm->getCollide() != nullptr),
				("getInterfaceMask bad for MODULE_COLLIDE (%s)",name.str()));
			DEBUG_ASSERTCRASH(
				((mt->m_whichInterfaces & (MODULEINTERFACE_CONTAIN)) != 0) == (bm->getContain() != nullptr),
				("getInterfaceMask bad for MODULE_CONTAIN (%s)",name.str()));
			DEBUG_ASSERTCRASH(
				((mt->m_whichInterfaces & (MODULEINTERFACE_CREATE)) != 0) == (bm->getCreate() != nullptr),
				("getInterfaceMask bad for MODULE_CREATE (%s)",name.str()));
			DEBUG_ASSERTCRASH(
				((mt->m_whichInterfaces & (MODULEINTERFACE_DAMAGE)) != 0) == (bm->getDamage() != nullptr),
				("getInterfaceMask bad for MODULE_DAMAGE (%s)",name.str()));
			DEBUG_ASSERTCRASH(
				((mt->m_whichInterfaces & (MODULEINTERFACE_DESTROY)) != 0) == (bm->getDestroy() != nullptr),
				("getInterfaceMask bad for MODULE_DESTROY (%s)",name.str()));
			DEBUG_ASSERTCRASH(
				((mt->m_whichInterfaces & (MODULEINTERFACE_DIE)) != 0) == (bm->getDie() != nullptr),
				("getInterfaceMask bad for MODULE_DIE (%s)",name.str()));
			DEBUG_ASSERTCRASH(
				((mt->m_whichInterfaces & (MODULEINTERFACE_SPECIAL_POWER)) != 0) == (bm->getSpecialPower() != nullptr),
				("getInterfaceMask bad for MODULE_SPECIAL_POWER (%s)",name.str()));
			DEBUG_ASSERTCRASH(		// (RA3SquishCollide says COLLIDE alone, and is an update too)
				((mt->m_whichInterfaces & (MODULEINTERFACE_UPDATE)) != 0) == (bm->getUpdate() != nullptr) || bm->getCollide() != nullptr,
				("getInterfaceMask bad for MODULE_UPDATE (%s)",name.str()));
			DEBUG_ASSERTCRASH(
				((mt->m_whichInterfaces & (MODULEINTERFACE_UPGRADE)) != 0) == (bm->getUpgrade() != nullptr),
				("getInterfaceMask bad for MODULE_UPGRADE (%s)",name.str()));
		}
#endif

		return mod;
	}

	return nullptr;

}

//-------------------------------------------------------------------------------------------------
/** Add a module template to our list of templates */
//-------------------------------------------------------------------------------------------------
void ModuleFactory::addModuleInternal( NewModuleProc proc, NewModuleDataProc dataproc, ModuleType type, const AsciiString& name, Int whichIntf )
{
	NameKeyType namekey = makeDecoratedNameKey(name, type);
	ModuleTemplate& mtm = m_moduleTemplateMap[namekey];	// this creates it if it does not exist already
	mtm.m_createProc = proc;
	mtm.m_createDataProc = dataproc;
	mtm.m_whichInterfaces = whichIntf;
}

//-------------------------------------------------------------------------------------------------
void ModuleFactory::crc( Xfer *xfer )
{
	for (ModuleDataList::iterator mdIt = m_moduleDataList.begin(); mdIt != m_moduleDataList.end(); ++mdIt)
	{
		((ModuleData *)(*mdIt))->crc(xfer);
	}
}

//-------------------------------------------------------------------------------------------------
void ModuleFactory::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	for (ModuleDataList::iterator mdIt = m_moduleDataList.begin(); mdIt != m_moduleDataList.end(); ++mdIt)
	{
		((ModuleData *)(*mdIt))->xfer(xfer);
	}
}

//-------------------------------------------------------------------------------------------------
void ModuleFactory::loadPostProcess()
{
}
