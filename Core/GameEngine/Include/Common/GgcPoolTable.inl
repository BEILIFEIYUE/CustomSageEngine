// Named pools: name, initial block count, overflow block count.
// The first matching name wins. Block size is sizeof(the class) at the first allocation, not a column here.
// Mirrors POOL_SIZES in rust/memory/archive/src/table.rs (the archived Rust table).
{ "PartitionContactListNode", 2048, 512 },
{ "BattleshipUpdate", 32, 32 },
{ "FlyToDestAndDestroyUpdate", 32, 32 },
{ "MusicTrack", 32, 32 },
{ "PositionalSoundPool", 32, 32 },
{ "GameMessage", 2048, 32 },
{ "NameKeyBucketPool", 9000, 1024 },
{ "ObjectSellInfo", 16, 16 },
{ "ProductionPrerequisitePool", 1024, 32 },
{ "RadarObject", 512, 32 },
{ "ResourceGatheringManager", 16, 16 },
{ "SightingInfo", 8192, 2048 },
{ "SpecialPowerTemplate", 84, 32 },
{ "StateMachinePool", 32, 32 },
{ "TeamPool", 128, 32 },
{ "RA3TeamPool", 128, 32 },	// OpenCNC: RA3Team.h, SageTeam.h
{ "SageTeamPool", 128, 32 },
{ "PlayerRelationMapPool", 128, 32 },
{ "TeamRelationMapPool", 128, 32 },
{ "TeamPrototypePool", 256, 32 },
{ "RA3TeamPrototypePool", 256, 32 },
{ "SageTeamPrototypePool", 256, 32 },
{ "TerrainType", 256, 32 },
{ "ThingTemplatePool", 2120, 32 },
{ "TunnelTracker", 16, 16 },
{ "Upgrade", 16, 16 },
{ "UpgradeTemplate", 128, 16 },
{ "Anim2D", 32, 32 },
{ "CommandButton", 1024, 256 },
{ "CommandSet", 820, 16 },
{ "DisplayString", 32, 32 },
{ "WebBrowserURL", 16, 16 },
{ "Drawable", 4096, 32 },
{ "Image", 2048, 32 },
{ "ParticlePool", 1400, 1024 },
{ "ParticleSystemTemplatePool", 1100, 32 },
{ "ParticleSystemPool", 1024, 32 },
{ "TerrainRoadType", 100, 32 },
{ "WindowLayoutPool", 32, 32 },
{ "AnimatedParticleSysBoneClientUpdate", 16, 16 },
{ "SwayClientUpdate", 32, 32 },
{ "BeaconClientUpdate", 64, 32 },
{ "AIGroupPool", 64, 32 },
{ "AIDockMachinePool", 256, 32 },
{ "AIGuardMachinePool", 32, 32 },
{ "AIGuardRetaliateMachinePool", 32, 32 },
{ "AITNGuardMachinePool", 32, 32 },
{ "PathNodePool", 8192, 1024 },
{ "PathPool", 256, 16 },
{ "WorkOrder", 32, 32 },
{ "TeamInQueue", 32, 32 },
{ "AIPlayer", 12, 4 },
{ "AISkirmishPlayer", 8, 8 },
{ "RA3AIPlayer", 16, 16 }, // Red Alert 3's skirmish AI (RA3AIPlayer.h, R8)
{ "RA3EngineAIPlayer", 16, 16 }, // the engine's AI classes as Red Alert 3 has them (RA3EngineAIPlayer.h)
{ "RA3EngineSkirmishPlayer", 16, 16 },
{ "RA3EngineAIPlayerOld", 16, 16 },	// for two old switches (RA3EngineAIPlayerOld.h)
{ "RA3EngineSkirmishPlayerOld", 16, 16 },
{ "AIStateMachine", 600, 32 },
{ "JetAIStateMachine", 64, 32 },
{ "RA3StateMachine", 600, 32 },	// OpenCNC (S2): Red Alert 3 units' AI state machine
{ "SageMachine", 600, 32 },	// OpenCNC (rules 4, F0): the SAGE games' AI state machines from their tables (SageFsm.h)
{ "SageChildMachine", 256, 32 },	// OpenCNC (rules 4, F0): their child machines
{ "SageGapState", 64, 32 },	// OpenCNC (rules 4, F0): their states the engine has no class for yet
{ "SageResetState", 32, 32 },	// OpenCNC (rules 4, IDA round 17 17.2.4): their machines' "reset the machine" (999997)
{ "SageEmptyState", 32, 32 },	// OpenCNC (rules 4, F2 part 3, IDA round 19 19.6.3.1): a child machine's number none of its rows is (609B20)
{ "RA3UnitIdleState", 600, 32 }, { "RA3UnitIdleOldState", 64, 32 }, { "RA3PlainIdleState", 128, 32 }, { "RA3DeleteUnitState", 256, 32 }, { "RA3PlainGarrisonedIdleState", 128, 32 }, { "RA3PlainGarrisonedState", 128, 32 }, { "RA3PickTargetFromSquadState", 256, 32 }, { "RA3UnitAttackSquadState", 256, 32 }, { "RA3AttackMoveRestState", 256, 32 }, { "RA3PlainGuardReturnState", 128, 32 }, { "RA3PlainGuardPassState", 128, 32 }, { "RA3PlainGuardIdleState", 128, 32 }, { "RA3PlainGuardState", 128, 32 }, { "RA3MoveToAndDeleteState", 256, 32 },	// OpenCNC (rules 4, F1): Red Alert 3's native root states (RA3FsmTable.cpp)
{ "RA3UnitBusyState", 600, 32 },
{ "RA3UnitDeadState", 600, 32 }, { "RA3UnitDeadOldState", 64, 32 },
{ "RA3UnitMoveOutOfTheWayState", 600, 32 },	// OpenCNC (rules 4, M3 item 3): 26 and its child's states (RA3FsmTable.cpp)
{ "RA3TimedIdleState", 64, 32 },
{ "RA3GetMoveAwayFromPathState", 64, 32 },
{ "RA3StartMoveState", 64, 32 },
{ "RA3RotateToPathState", 64, 32 },
{ "RA3MoveOnPathOldState", 64, 32 },
{ "RA3UnitMoveToGoalState", 600, 32 },	// OpenCNC (rules 4, F2): 1 and its child 803CB0's states (RA3FsmTable.cpp)
{ "RA3AttemptSkipMoveState", 256, 32 },
{ "RA3CreatePathState", 256, 32 },
{ "RA3MoveToGoalOnPathState", 256, 32 },
{ "RA3RotateToAngleState", 256, 32 },
{ "RA3UnitFollowPathState", 256, 32 },	// OpenCNC (rules 4, F2 part 2): 6 / 7, 2-5 and their children's states (RA3FsmTable.cpp)
{ "RA3UnitFollowWaypointPathState", 256, 32 },
{ "RA3StartPathMoveState", 256, 32 },
{ "RA3EndPathMoveState", 256, 32 },
{ "RA3StartWaypointPathMoveState", 256, 32 },
{ "RA3EndWaypointPathMoveState", 256, 32 },
{ "RA3CreatePathExactState", 64, 32 },
{ "RA3UnitAttackObjectState", 600, 32 },	// OpenCNC (rules 4, F3): 10 / 11 / 9 and their children's states (RA3FsmTable.cpp)
{ "RA3UnitAttackPositionState", 256, 32 },
{ "RA3AimFireState", 600, 32 },
{ "RA3MoveToAttackState", 600, 32 },
{ "RA3FindReplacementState", 256, 32 },
{ "RA3CreateAttackPathState", 256, 32 },
{ "RA3WallGapState", 64, 32 },
{ "RA3SetGoalToTargetState", 64, 32 },
{ "RA3LocateNodeState", 64, 32 },	// OpenCNC (rules 4, F11): the ore miners' loop and its children 801070 / 800A80 (RA3FsmTable.cpp)
{ "RA3LocateRefineryState", 64, 32 },
{ "RA3OreDockState", 64, 32 },
{ "RA3DockCanGoDirectState", 64, 32 },
{ "RA3GetBestBoneState", 64, 32 },
{ "RA3DockMoveToGoalState", 64, 32 },
{ "RA3UpdateNodeState", 64, 32 },
{ "RA3SetDestinationBoneState", 64, 32 },
{ "RA3DockActionState", 64, 32 },
{ "RA3OreNodeState", 64, 32 },	// OpenCNC (rules 4, M4): 810440's states (RA3FsmTable.cpp)
{ "RA3KillMinerState", 64, 32 },
{ "RA3EnterGoalState", 64, 32 },	// OpenCNC (rules 4, F6): 15 / 38 / 28 and their children 802190 / 802370 / 803590 (RA3FsmTable.cpp)
{ "RA3CanEnterState", 64, 32 },
{ "RA3ExitGoalState", 64, 32 },
{ "RA3MoveToAndEvacuateState", 64, 32 },
{ "RA3EvacuateState", 64, 32 },
{ "RA3MoveToGoalAndEnterState", 64, 32 },	// OpenCNC (rules 4, S-C1): 54 MoveToGoalAndEnter and its child 803EC0 (RA3FsmTable.cpp)
{ "RA3SetGoalPosNowState", 64, 32 },
{ "RAUGuardObjectState", 32, 32 },
{ "RAUComputeGuardPositionState", 32, 32 },	// Uprising: 80 GuardObject's child (RA3FsmTable.cpp)
{ "RA3ResetEnterState", 64, 32 },
{ "RA3CaptureOverTimeState", 64, 32 },
{ "RA3UnitAttackMoveToGoalState", 600, 32 },	// OpenCNC (rules 4, F4): root 33 (RA3FsmTable.cpp)
{ "RA3UnitGuardState", 600, 32 },	// OpenCNC (rules 4, F5): roots 16 / 79 (RA3FsmTable.cpp)
{ "RA3UnitGarrisonedState", 256, 32 },	// OpenCNC (rules 4, F9): root 77 and its child 8205F0's 0 (RA3FsmTable.cpp)
{ "RA3HostedJetState", 128, 32 },	// OpenCNC (rules 4, F10): aircraft machines (RA3FsmTable.cpp / JetAIUpdate.cpp)
{ "RA3ReturnForLandingState", 128, 32 },	// OpenCNC (rules 4, F10): aircraft machines (RA3FsmTable.cpp / JetAIUpdate.cpp)
{ "RA3ParkedState", 128, 32 }, { "RA3ParkedOldState", 32, 32 },	// OpenCNC (rules 4, F10): aircraft machines (RA3FsmTable.cpp / JetAIUpdate.cpp)
{ "RA3RequestClearanceState", 128, 32 },	// OpenCNC (rules 4, F10): aircraft machines (RA3FsmTable.cpp / JetAIUpdate.cpp)
{ "RA3WaitForClearanceState", 128, 32 },	// OpenCNC (rules 4, F10): aircraft machines (RA3FsmTable.cpp / JetAIUpdate.cpp)
{ "RA3AirRunPointState", 128, 32 },	// OpenCNC (rules 4, F10): aircraft machines (RA3FsmTable.cpp / JetAIUpdate.cpp)
{ "RA3AirVerticalState", 128, 32 },	// OpenCNC (rules 4, F10): aircraft machines (RA3FsmTable.cpp / JetAIUpdate.cpp)
{ "RA3AirHoverOrientState", 128, 32 },	// OpenCNC (rules 4, F10): aircraft machines (RA3FsmTable.cpp / JetAIUpdate.cpp)
{ "RA3ReturnToSourceState", 128, 32 },	// OpenCNC (rules 4, F10, round 24 B C): mode 14's 54 (RA3FsmTable.cpp)
{ "RA3EnterAndDieState", 128, 32 },	// OpenCNC (rules 4, F10, round 24 B C): 804220's 15 (RA3FsmTable.cpp)
{ "RA3AirLandingState", 128, 32 },	// 1.12's 1019, 28 and 68 with their children (RA3FsmTable.cpp)
{ "RA3ChuteState", 32, 32 },	// 1.12's 107 with its children (RA3FsmTable.cpp)
{ "RA3MoveToRallyPointState", 128, 32 },	// OpenCNC (rules 4, SM-14 1007): the aircraft roots' 1007 (RA3FsmTable.cpp)
{ "RA3GarrisonedIdleState", 256, 32 },
{ "RA3UnitHoldGroundState", 256, 32 },	// OpenCNC (rules 4, F8): root 94 (RA3FsmTable.cpp)
{ "RA3StanceIdleState", 600, 32 },	// OpenCNC (rules 4, F8): 95 and 8016A0's / 820760's 0 (RA3FsmTable.cpp)
{ "RA3DisguiseState", 64, 32 },	// OpenCNC (rules 4, round 24 D (c)): mode 12's 2000 (RA3FsmTable.cpp)
{ "RA3DisguiseWhenIdleState", 128, 32 },	// OpenCNC (rules 4, round 24 D (c)): mode 12's DisguiseWhenIdle / 95 (RA3FsmTable.cpp)
{ "RA3DoSpecialPowerState", 128, 32 },	// OpenCNC (rules 4, F7 / c7): 96 UnitAIDoSpecialPowerState (RA3FsmTable.cpp)
{ "RA3Mover", 600, 32 },	// OpenCNC (rules 4, M1): Red Alert 3 ground units' movers (RA3Mover.h)
{ "HeliAIStateMachine", 64, 32 },
{ "AIAttackMoveStateMachine", 2048, 32 },
{ "AIAttackThenIdleStateMachine", 512, 32 },
{ "AttackStateMachine", 512, 32 },
{ "CrateTemplate", 32, 32 },
{ "ExperienceTrackerPool", 2048, 512 },
{ "RA3ExperienceTrackerPool", 2048, 512 },
{ "FiringTrackerPool", 4096, 256 },
{ "ObjectRepulsorHelper", 1024, 256 },
{ "ObjectSMCHelperPool", 2048, 256 },
{ "ObjectWeaponStatusHelperPool", 4096, 256 },
{ "ObjectDefectionHelperPool", 2048, 256 },
{ "StatusDamageHelper", 1500, 256 },
{ "SubdualDamageHelper", 1500, 256 },
{ "TempWeaponBonusHelper", 4096, 256 },
{ "Locomotor", 2048, 32 },
{ "LocomotorTemplate", 192, 32 },
{ "ObjectPool", 1500, 256 },
{ "SimpleObjectIteratorPool", 32, 32 },
{ "SimpleObjectIteratorClumpPool", 4096, 32 },
{ "PartitionDataPool", 2048, 512 },
{ "BuildEntry", 32, 32 },
{ "Weapon", 4096, 32 },
{ "WeaponTemplate", 360, 32 },
{ "RA3Weapon", 4096, 32 },
{ "RA3WeaponTemplate", 360, 32 },
{ "AIUpdateInterface", 600, 32 },
{ "ActiveBody", 1024, 32 },
{ "ActiveShroudUpgrade", 32, 32 },
{ "AssistedTargetingUpdate", 32, 32 },
{ "AudioEventInfo", 4096, 64 },
{ "AudioRequest", 256, 8 },
{ "AutoHealBehavior", 1024, 256 },
{ "WeaponBonusUpdate", 16, 16 },
{ "GrantStealthBehavior", 4096, 32 },
{ "NeutronBlastBehavior", 4096, 32 },
{ "CountermeasuresBehavior", 256, 32 },
{ "BaseRegenerateUpdate", 128, 32 },
{ "BoneFXDamage", 64, 32 },
{ "BoneFXUpdate", 64, 32 },
{ "BridgeBehavior", 4, 4 },
{ "BridgeTowerBehavior", 32, 32 },
{ "BridgeScaffoldBehavior", 32, 32 },
{ "CaveContain", 16, 16 },
{ "HealContain", 32, 32 },
{ "CreateCrateDie", 256, 128 },
{ "CreateObjectDie", 1024, 32 },
{ "EjectPilotDie", 1024, 32 },
{ "CrushDie", 1024, 32 },
{ "DamDie", 8, 8 },
{ "DeliverPayloadStateMachine", 32, 32 },
{ "DeliverPayloadAIUpdate", 32, 32 },
{ "DeletionUpdate", 128, 32 },
{ "SmartBombTargetHomingUpdate", 8, 8 },
{ "DynamicAudioEventInfo", 16, 256 },
{ "HackInternetStateMachine", 32, 32 },
{ "HackInternetAIUpdate", 32, 32 },
{ "MissileAIUpdate", 512, 32 },
{ "DumbProjectileBehavior", 64, 32 },
{ "DestroyDie", 1024, 32 },
{ "UpgradeDie", 128, 32 },
{ "KeepObjectDie", 128, 32 },
{ "DozerAIUpdate", 32, 32 },
{ "DynamicGeometryInfoUpdate", 16, 16 },
{ "DynamicShroudClearingRangeUpdate", 128, 16 },
{ "FXListDie", 1024, 32 },
{ "FireSpreadUpdate", 2048, 128 },
{ "FirestormDynamicGeometryInfoUpdate", 16, 16 },
{ "FireWeaponCollide", 2048, 32 },
{ "FireWeaponUpdate", 32, 32 },
{ "FlammableUpdate", 512, 256 },
{ "FloatUpdate", 512, 128 },
{ "TensileFormationUpdate", 256, 32 },
{ "GarrisonContain", 256, 32 },
{ "HealCrateCollide", 32, 32 },
{ "HeightDieUpdate", 32, 32 },
{ "FireWeaponWhenDamagedBehavior", 32, 32 },
{ "FireWeaponWhenDeadBehavior", 128, 64 },
{ "GenerateMinefieldBehavior", 32, 32 },
{ "HelicopterSlowDeathBehavior", 64, 32 },
{ "ParkingPlaceBehavior", 32, 32 },
{ "FlightDeckBehavior", 8, 8 },
{ "POWTruckAIUpdate", 32, 32 },
{ "POWTruckBehavior", 32, 32 },
{ "PrisonBehavior", 32, 32 },
{ "PrisonVisual", 32, 32 },
{ "PropagandaCenterBehavior", 16, 16 },
{ "PropagandaTowerBehavior", 16, 16 },
{ "BunkerBusterBehavior", 16, 16 },
{ "ObjectTracker", 128, 32 },
{ "OCLUpdate", 16, 16 },
{ "BodyParticleSystem", 196, 64 },
{ "HighlanderBody", 2048, 128 },
{ "UndeadBody", 32, 32 },
{ "HordeUpdate", 128, 32 },
{ "ImmortalBody", 128, 256 },
{ "InactiveBody", 2048, 32 },
{ "InstantDeathBehavior", 512, 32 },
{ "LaserUpdate", 32, 32 },
{ "PointDefenseLaserUpdate", 32, 32 },
{ "CleanupHazardUpdate", 32, 32 },
{ "AutoFindHealingUpdate", 256, 32 },
{ "CommandButtonHuntUpdate", 512, 8 },
{ "PilotFindVehicleUpdate", 256, 32 },
{ "DemoTrapUpdate", 32, 32 },
{ "ParticleUplinkCannonUpdate", 16, 16 },
{ "SpectreGunshipUpdate", 8, 8 },
{ "SpectreGunshipDeploymentUpdate", 8, 8 },
{ "BaikonurLaunchPower", 4, 4 },
{ "RadiusDecalUpdate", 16, 16 },
{ "BattlePlanUpdate", 32, 32 },
{ "LifetimeUpdate", 32, 32 },
{ "LocomotorSetUpgrade", 512, 128 },
{ "LockWeaponCreate", 64, 128 },
{ "AutoDepositUpdate", 256, 32 },
{ "NeutronMissileUpdate", 512, 32 },
{ "MoneyCrateCollide", 48, 16 },
{ "NeutronMissileSlowDeathBehavior", 8, 8 },
{ "OpenContain", 128, 32 },
{ "OverchargeBehavior", 32, 32 },
{ "OverlordContain", 32, 32 },
{ "HelixContain", 32, 32 },
{ "ParachuteContain", 128, 32 },
{ "PhysicsBehavior", 600, 32 },
{ "PoisonedBehavior", 512, 64 },
{ "ProductionEntry", 32, 32 },
{ "ProductionUpdate", 256, 32 },
{ "ProjectileStreamUpdate", 32, 32 },
{ "ProneUpdate", 128, 32 },
{ "QueueProductionExitUpdate", 32, 32 },
{ "RadarUpdate", 16, 16 },
{ "RadarUpgrade", 16, 16 },
{ "AnimationSteeringUpdate", 1024, 32 },
{ "SupplyWarehouseCripplingBehavior", 16, 16 },
{ "CostModifierUpgrade", 32, 32 },
{ "CashBountyPower", 32, 32 },
{ "CleanupAreaPower", 32, 32 },
{ "ObjectCreationUpgrade", 196, 32 },
{ "MinefieldBehavior", 256, 32 },
{ "JetSlowDeathBehavior", 64, 32 },
{ "BattleBusSlowDeathBehavior", 64, 32 },
{ "RebuildHoleBehavior", 64, 32 },
{ "RebuildHoleExposeDie", 64, 32 },
{ "RepairDockUpdate", 32, 32 },
{ "PrisonDockUpdate", 32, 32 },
{ "RailedTransportDockUpdate", 16, 16 },
{ "RailedTransportAIUpdate", 16, 16 },
{ "RailedTransportContain", 16, 16 },
{ "RailroadBehavior", 16, 16 },
{ "SalvageCrateCollide", 32, 32 },
{ "ShroudCrateCollide", 32, 32 },
{ "SlavedUpdate", 64, 32 },
{ "SlowDeathBehavior", 1400, 256 },
{ "SpyVisionUpdate", 16, 16 },
{ "DefaultProductionExitUpdate", 32, 32 },
{ "SpawnPointProductionExitUpdate", 32, 32 },
{ "SpawnBehavior", 32, 32 },
{ "SpecialPowerCompletionDie", 32, 32 },
{ "SpecialPowerCreate", 32, 32 },
{ "PreorderCreate", 32, 32 },
{ "SpecialAbility", 512, 32 },
{ "SpecialAbilityUpdate", 512, 32 },
{ "MissileLauncherBuildingUpdate", 32, 32 },
{ "SquishCollide", 512, 32 },
{ "StructureBody", 512, 64 },
{ "HiveStructureBody", 64, 32 },
{ "StructureCollapseUpdate", 32, 32 },
{ "StructureToppleUpdate", 32, 32 },
{ "SupplyCenterCreate", 32, 32 },
{ "SupplyCenterDockUpdate", 32, 32 },
{ "SupplyCenterProductionExitUpdate", 32, 32 },
{ "SupplyTruckStateMachine", 256, 32 },
{ "SupplyTruckAIUpdate", 32, 32 },
{ "SupplyWarehouseCreate", 48, 16 },
{ "SupplyWarehouseDockUpdate", 48, 16 },
{ "EnemyNearUpdate", 1024, 32 },
{ "TechBuildingBehavior", 32, 32 },
{ "ToppleUpdate", 256, 128 },
{ "TransitionDamageFX", 384, 128 },
{ "TransportAIUpdate", 64, 32 },
{ "TransportContain", 128, 32 },
{ "RiderChangeContain", 128, 32 },
{ "InternetHackContain", 16, 16 },
{ "TunnelContain", 8, 8 },
{ "TunnelContainDie", 32, 32 },
{ "TunnelCreate", 32, 32 },
{ "TurretAI", 256, 32 },
{ "TurretStateMachine", 128, 32 },
{ "TurretSwapUpgrade", 512, 128 },
{ "UnitCrateCollide", 32, 32 },
{ "UnpauseSpecialPowerUpgrade", 32, 32 },
{ "VeterancyCrateCollide", 32, 32 },
{ "VeterancyGainCreate", 512, 128 },
{ "ConvertToCarBombCrateCollide", 256, 128 },
{ "ConvertToHijackedVehicleCrateCollide", 256, 128 },
{ "SabotageCommandCenterCrateCollide", 256, 128 },
{ "SabotageFakeBuildingCrateCollide", 256, 128 },
{ "SabotageInternetCenterCrateCollide", 256, 128 },
{ "SabotageMilitaryFactoryCrateCollide", 256, 128 },
{ "SabotagePowerPlantCrateCollide", 256, 128 },
{ "SabotageSuperweaponCrateCollide", 256, 128 },
{ "SabotageSupplyCenterCrateCollide", 256, 128 },
{ "SabotageSupplyDropzoneCrateCollide", 256, 128 },
{ "JetAIUpdate", 64, 32 },
{ "ChinookAIUpdate", 32, 32 },
{ "WanderAIUpdate", 32, 32 },
{ "WaveGuideUpdate", 16, 16 },
{ "WeaponBonusUpgrade", 512, 128 },
{ "WeaponSetUpgrade", 512, 128 },
{ "ArmorUpgrade", 512, 128 },
{ "WorkerAIUpdate", 128, 128 },
{ "WorkerStateMachine", 128, 128 },
{ "ChinookAIStateMachine", 32, 32 },
{ "DeployStyleAIUpdate", 32, 32 },
{ "AssaultTransportAIUpdate", 64, 32 },
{ "StreamingArchiveFile", 8, 8 },
{ "DozerActionStateMachine", 256, 32 },
{ "DozerPrimaryStateMachine", 256, 32 },
{ "W3DDisplayString", 1400, 128 },
{ "W3DDefaultDraw", 1024, 128 },
{ "W3DDebrisDraw", 128, 128 },
{ "W3DDependencyModelDraw", 64, 64 },
{ "W3DLaserDraw", 32, 32 },
{ "W3DModelDraw", 2048, 512 },
{ "W3DOverlordTankDraw", 64, 64 },
{ "W3DOverlordTruckDraw", 64, 64 },
{ "W3DOverlordAircraftDraw", 64, 64 },
{ "W3DPoliceCarDraw", 32, 32 },
{ "W3DProjectileStreamDraw", 32, 32 },
{ "W3DRopeDraw", 32, 32 },
{ "W3DScienceModelDraw", 32, 32 },
{ "W3DSupplyDraw", 40, 16 },
{ "W3DTankDraw", 256, 32 },
{ "W3DTreeDraw", 16, 16 },
{ "W3DPropDraw", 16, 16 },
{ "W3DTracerDraw", 64, 32 },
{ "RA3ModelDraw", 64, 32 }, // Red Alert 3 base model draw (RA3ModelDraw.h)
{ "RA3ScriptedModelDraw", 512, 64 }, // Red Alert 3 ScriptedModelDraw (RA3ScriptedModelDraw.h)
{ "RA3TankDraw", 64, 32 }, // Red Alert 3 TankDraw (RA3TankDraw.h)
{ "RA3TruckDraw", 64, 32 }, // Red Alert 3 TruckDraw (RA3TruckDraw.h)
{ "RA3PropDraw", 256, 64 }, // Red Alert 3 PropDraw (RA3PropDraw.h)
{ "RA3LaserDraw", 32, 16 }, // Red Alert 3 LaserDraw (RA3LaserDraw.h)
{ "RA3StreamDraw", 16, 16 }, // Red Alert 3 Uprising StreamDraw (RA3StreamDraw.h)
{ "RA3TracerDraw", 32, 16 }, // Red Alert 3 tracers (RA3BeamDraw.h)
{ "RA3WeaponScatterEffectUpdate", 32, 16 }, // Red Alert 3 WeaponScatterEffectUpdate (RA3WeaponScatterEffectUpdate.h)
{ "RA3LaserScatterUpdate", 32, 16 }, // Red Alert 3 LaserScatterUpdate (RA3LaserScatterUpdate.h)
{ "RA3FireWeaponUpdate", 32, 16 }, // Red Alert 3 effect objects' weapons (RA3FireWeaponUpdate.h)
{ "SageAttributeModifierPool", 256, 32 }, // Red Alert 3 attribute modifiers (SageAttributeModifierPool.h)
{ "RA3LevelUpUpgrade", 256, 32 }, // Red Alert 3 veterancy from upgrades (RA3Upgrades.h)
{ "RA3AttributeModifierUpgrade", 128, 32 }, // Red Alert 3 attribute modifiers from upgrades (RA3Upgrades.h)
{ "RA3StatusBitsUpgrade", 256, 32 }, // Red Alert 3 statuses from upgrades (RA3Upgrades.h)
{ "RA3StancesBehavior", 512, 64 }, // Red Alert 3 stances (RA3StancesBehavior.h)
{ "RA3WeaponSetUpdate", 512, 64 }, // Red Alert 3 WeaponSetUpdate (RA3WeaponSetUpdate.h)
{ "RA3CrateCollide", 32, 16 }, // Red Alert 3 CrateCollide (RA3CrateCollide.h)
{ "RA3RandomCrateCollide", 32, 16 }, // Red Alert 3 RandomCrateCollide (RA3RandomCrateCollide.h)
{ "RA3SubObjectsUpgrade", 256, 64 }, // Red Alert 3 SubObjectsUpgrade (RA3SubObjectsUpgrade.h)
{ "RA3ModelConditionUpgrade", 256, 64 }, // Red Alert 3 ModelConditionUpgrade (RA3ModelConditionUpgrade.h)
{ "RA3FXListBehavior", 512, 64 }, // Red Alert 3 FXListBehavior (RA3FXListBehavior.h)
{ "RA3SquishCollide", 512, 64 }, // Red Alert 3 SquishCollide (RA3SquishCollide.h)
{ "RA3EngineerContain", 128, 32 }, // Red Alert 3 EngineerContain (RA3EngineerContain.h)
{ "RA3InfiltratorContain", 256, 64 }, // Red Alert 3 InfiltratorContain (RA3InfiltratorContain.h)
{ "RA3ToggleAbilityUpdate", 256, 32 }, // Red Alert 3 toggle abilities (RA3ToggleAbilityUpdate.h)
{ "RA3SpecialAbilityUpdate", 64, 32 }, // Red Alert 3 SpecialAbilityUpdate (RA3SpecialAbilityUpdate.h)
{ "RA3WeaponFireSpecialAbilityUpdate", 64, 32 }, // Red Alert 3 WeaponFireSpecialAbilityUpdate
{ "RA3ReplaceSelfSpecialAbility", 64, 32 }, // Red Alert 3 ReplaceSelfSpecialAbility
{ "RA3ProjectileReplaceSelfSpecialAbility", 16, 16 }, // Red Alert 3 Uprising ProjectileReplaceSelfSpecialAbility
{ "RA3AssembleStructureSpecialAbilityUpdate", 16, 16 }, // Red Alert 3 AssembleStructureSpecialAbilityUpdate
{ "RA3DominateEnemySpecialPower", 16, 16 }, // Red Alert 3 DominateEnemySpecialPower
{ "RA3BeamSpecialAbilityUpdate", 16, 16 }, // Red Alert 3 Uprising BeamSpecialAbilityUpdate
{ "RA3ChargeWeaponUpdate", 32, 16 }, // Red Alert 3 ChargeWeaponUpdate
{ "RA3InvalidTargetsDeathUpdate", 32, 16 }, // Red Alert 3 InvalidTargetsDeathUpdate
{ "RA3OCLMonitorUpdate", 32, 16 }, // Red Alert 3 OCLMonitorUpdate
{ "RA3HitReactionBehavior", 128, 32 }, // Red Alert 3 HitReactionBehavior
{ "RA3AimWeaponBehavior", 64, 32 }, // Red Alert 3 AimWeaponBehavior
{ "RA3EmotionTrackerUpdate", 256, 64 }, // Red Alert 3 EmotionTrackerUpdate
{ "RA3AttackAssistResponseBehavior", 64, 32 }, // Red Alert 3 AttackAssistResponseBehavior
{ "RA3NotifyWhenAttackingBehavior", 32, 16 }, // Red Alert 3 NotifyWhenAttackingBehavior
{ "RA3MovementSpecialPower", 32, 16 }, // Red Alert 3 MovementSpecialPower (RA3MovementSpecialPower.h)
{ "RA3AttachUpdate", 64, 32 }, // Red Alert 3 AttachUpdate (RA3AttachUpdate.h)
{ "RA3MoneyGainAttachUpdate", 32, 16 }, // Red Alert 3 MoneyGainAttachUpdate (RA3MoneyGainAttachUpdate.h)
{ "RA3EjectPassengersUpdate", 32, 16 }, // Red Alert 3 passengers thrown out (RA3EjectPassengersUpdate.h)
{ "RA3StoreCurrentStateUpdate", 16, 16 }, // Red Alert 3 StoreCurrentStateUpdate (RA3StoreCurrentStateUpdate.h)
{ "RA3ReconstituteStateSpecialAbility", 16, 16 }, // Red Alert 3 ReconstituteStateSpecialAbility (RA3ReconstituteStateSpecialAbility.h)
{ "RA3LiftObjectUpdate", 16, 16 }, // Red Alert 3 Yuriko's psychic crush (RA3LiftObjectUpdate.h)
{ "RA3GrapplingHookUpdate", 32, 16 }, // Red Alert 3 the Apocalypse's harpoon (RA3GrapplingHookUpdate.h)
{ "RA3SpecialDisguiseUpdate", 16, 16 }, // Red Alert 3 SpecialDisguiseUpdate (RA3SpecialDisguiseUpdate.h)
{ "RA3QueueDockBehavior", 64, 16 }, // Red Alert 3 QueueDockBehavior (RA3QueueDockBehavior.h)
{ "RA3OreNodeBehavior", 48, 16 }, // Red Alert 3 OreNodeBehavior (RA3OreNodeBehavior.h)
{ "RA3AssistedPlacementBehavior", 16, 16 }, // Red Alert 3 AssistedPlacementBehavior (RA3AssistedPlacementBehavior.h)
{ "RA3AssistedPlacementInfoBehavior", 48, 16 }, // Red Alert 3 AssistedPlacementInfoBehavior (RA3AssistedPlacementInfoBehavior.h)
{ "RA3InvisibilityBroadcastUpdate", 16, 16 }, // Red Alert 3 the Mirage tank's field (RA3InvisibilityBroadcastUpdate.h)
{ "RA3LinearDamageUpdate", 16, 16 }, // Red Alert 3 LinearDamageUpdate (RA3LinearDamageUpdate.h)
{ "RA3CircularDamageUpdate", 16, 16 }, // Red Alert 3 CircularDamageUpdate (RA3CircularDamageUpdate.h)
{ "RA3LaserStateModule", 128, 32 }, // Red Alert 3 LaserStateModule (RA3LaserStateModule.h)
{ "RA3SweepingLaserStateModule", 32, 16 }, // Red Alert 3 SweepingLaserStateModule (RA3SweepingLaserStateModule.h)
{ "RA3ConvergingLaserStateModule", 32, 16 }, // Red Alert 3 ConvergingLaserStateModule (RA3ConvergingLaserStateModule.h)
{ "RA3StreamStateModule", 16, 16 }, // Red Alert 3 Uprising StreamStateModule (RA3StreamStateModule.h)
{ "RA3DamageSphereUpdate", 16, 16 }, // Red Alert 3 Uprising DamageSphereUpdate (RA3DamageSphereUpdate.h)
{ "RA3ShieldSphereUpdate", 16, 16 }, // Red Alert 3 ShieldSphereUpdate (RA3ShieldSphereUpdate.h)
{ "RA3YurikoShieldSphereUpdate", 16, 16 }, // Red Alert 3 Uprising YurikoShieldSphereUpdate (RA3YurikoShieldSphereUpdate.h)
{ "RA3FireWeaponCollide", 32, 32 }, // Red Alert 3 torpedoes going off on what they run into (RA3FireWeaponCollide.h)
{ "RA3MagneticEffectUpdate", 16, 16 }, // Red Alert 3 the Assault destroyer's black hole armor (RA3MagneticEffectUpdate.h)
{ "RA3PrematureDischargeSpecialPower", 16, 16 }, // Red Alert 3 PrematureDischargeSpecialPower (RA3PrematureDischargeSpecialPower.h)
{ "RA3SecondaryObjectListenerModule", 128, 32 }, // Red Alert 3 SecondaryObjectListenerModule (RA3SecondaryObjectListenerModule.h)
{ "RA3LoseHealthUpdate", 16, 16 }, // Red Alert 3 health lost while a toggle is on (RA3LoseHealthUpdate.h)
{ "RA3SecondaryDamageTracker", 1024, 128 }, // Red Alert 3 the cold an object takes (RA3SecondaryDamageTracker.h)
{ "RA3SpiderHoleUpdate", 32, 32 }, // Red Alert 3 the tank buster's hole (RA3SpiderHoleUpdate.h)
{ "RA3ModelConditionAudioLoopClientBehavior", 1024, 128 }, // Red Alert 3 ModelConditionAudioLoopClientBehavior
{ "RA3LargeGroupAudioClientUpdate", 256, 64 }, // Red Alert 3 LargeGroupAudioClientUpdate
{ "RA3SoundSelectorClientUpdate", 64, 32 }, // C&C3 RandomSoundSelectorClientBehavior
{ "RA3ModelConditionSoundSelectorClientBehavior", 256, 64 }, // Red Alert 3 ModelConditionSoundSelectorClientBehavior
{ "RA3UpgradeSoundSelectorClientBehavior", 32, 16 }, // Red Alert 3 UpgradeSoundSelectorClientBehavior
{ "RA3ModelConditionEvaEventSelectorClientBehavior", 32, 16 }, // Red Alert 3 ModelConditionEvaEventSelectorClientBehavior
{ "RA3AnimationSoundClientBehavior", 512, 64 }, // Red Alert 3 AnimationSoundClientBehavior
{ "RA3BezierProjectileUpdate", 256, 64 }, // Red Alert 3 unified BezierProjectileBehavior (projectiles & ProjectileSelf units) (RA3BezierProjectileUpdate.h)
{ "CC3ConstructionQueue", 32, 16 }, // C&C3 / KW construction yards building, then putting down (CC3ConstructionQueue.h)
{ "RA3StructureUnpackUpdate", 256, 64 }, // Red Alert 3 StructureUnpackUpdate (RA3StructureUnpackUpdate.h)
{ "RA3UnitUnpackUpdate", 16, 16 }, // Red Alert 3 Uprising UnitUnpackUpdate (RA3UnitUnpackUpdate.h)
{ "RA3StructureSellUpdate", 256, 64 }, // Red Alert 3 buildings being sold (RA3Construction.h)
{ "RA3RepairUpdate", 256, 64 }, // Red Alert 3 buildings repairing themselves (RA3Construction.h)
{ "RA3WallPiece", 256, 64 }, // Red Alert 3 wall pieces: segments and posts (RA3Construction.h)
{ "RA3BuildingDestruction", 256, 64 }, // Red Alert 3 buildings destroyed: debris clouds at their bones (RA3Construction.h)
{ "RA3TechUpgrade", 64, 32 }, // Red Alert 3 tech levels handed to the factories round it (RA3Upgrades.h)
{ "RA3TechUpgradeReceiver", 128, 32 }, // Red Alert 3 factories taking the tech level of a yard near them (RA3Upgrades.h)
{ "RA3DieOnProducerDeath", 64, 32 }, // Red Alert 3 drones dying with what made them (RA3Drones.h)
{ "RA3SlavedUpdate", 128, 32 }, // Red Alert 3 SlavedUpdate (RA3SlavedUpdate.h)
{ "RA3SpawnedSlaveUpdate", 16, 16 }, // Red Alert 3 Uprising SpawnedSlaveUpdate (RA3SpawnedSlaveUpdate.h)
{ "RA3SlaveWatcher", 128, 32 }, // Red Alert 3 masters losing an upgrade with their slave (RA3Drones.h)
{ "RA3PassiveAreaEffect", 128, 32 }, // Red Alert 3 healing around or of what it is attached to (RA3Drones.h)
{ "RA3LandHereState", 32, 32 }, // Red Alert 3 transport helicopters landing where they are (JetAIUpdate.cpp)
{ "RA3BombardAreaUpdate", 32, 16 }, // Red Alert 3 weapons fired round an object (RA3PlayerPowers.h)
{ "RA3SuckUpObjectsUpdate", 32, 16 }, // Red Alert 3 the Magnetic Satellite's lifting (RA3PlayerPowers.h)
{ "RA3SqueezeFlingUpdate", 32, 16 }, // Red Alert 3 the Magnetic Singularity's crushing (RA3PlayerPowers.h)
{ "RA3DestroyObjectsUpdate", 32, 16 }, // Red Alert 3 objects taken off the map round an object (RA3PlayerPowers.h)
{ "RA3ParabolicCurveUpdate", 32, 16 }, // Red Alert 3 an airstrike's bomber (RA3PlayerPowers.h)
{ "RA3StrafeAreaUpdate", 32, 16 }, // Red Alert 3 a plane sent at a place (RA3PlayerPowers.h)
{ "RA3StoreObjectsSpecialPower", 32, 16 }, // Red Alert 3 StoreObjectsSpecialPower (RA3StoreObjectsSpecialPower.h)
{ "RA3TeleportStoredObjectsSpecialPower", 32, 16 }, // Red Alert 3 TeleportStoredObjectsSpecialPower (RA3TeleportStoredObjectsSpecialPower.h)
{ "RA3TeleportStoredObjectsUpdate", 32, 16 }, // Red Alert 3 TeleportStoredObjectsUpdate (RA3TeleportStoredObjectsUpdate.h)
{ "RA3AttributeModifierAuraUpdate", 32, 16 }, // Red Alert 3 an aura (RA3Superweapons.h)
{ "RA3GatherEjectUpdate", 32, 16 }, // Red Alert 3 the Vacuum Imploder's pull (RA3Superweapons.h)
{ "RA3EncloseUpdate", 32, 16 }, // Red Alert 3 the Nanoswarm Hive's dome (RA3Superweapons.h)
{ "RA3MonitorSpecialPowerTimerUpdate", 32, 16 }, // Red Alert 3 a superweapon's look when ready (RA3Superweapons.h)
{ "RA3MonitorConditionUpdate", 32, 16 }, // OpenCNC (rules 4, E82 11-29, MT-9) Red Alert 3's MonitorConditionUpdate: the Japanese miners' ore dump (SupplyTruckAIUpdate.h)
{ "RA3StrafeChooser", 16, 16 }, // OpenCNC (rules 4, E212 12-08, 9-5 STRAFE_CHOOSER) Red Alert 3's StrafeAreaTargetChooser: the Final Squadron's seeds (RA3PlayerPowers.h)
{ "RA3AssignSlavesPower", 32, 16 }, // OpenCNC (rules 4, E215 12-08, 9-2b ASSIGN_SLAVES) Red Alert 3's AssignSlavesTargetObjectSpecialPower: the Repair Vehicle button (RA3AttachUpdate.h)
{ "RA3SlaughterHordeContain", 32, 16 }, // Red Alert 3 SlaughterHordeContain (RA3SlaughterHordeContain.h)
{ "RA3EvaAnnounceClientCreate", 32, 16 }, // Red Alert 3 EvaAnnounceClientCreate (RA3EvaAnnounceClientCreate.h)
{ "RA3EvaAnnounceSpecialPowerReadyClientUpdate", 64, 32 }, // Red Alert 3 EvaAnnounceSpecialPowerReadyClientUpdate
{ "RA3RadarBehavior", 32, 16 }, // Red Alert 3 an object that gives its owner radar (RA3Intel.h)
{ "RA3CaptureAndGiveUpgrade", 32, 16 }, // Red Alert 3 the tech buildings' upgrades for their player (RA3Intel.h)
{ "RA3LineSegmentDamageUpdate", 32, 16 }, // Red Alert 3 the trail an irradiated unit leaves (RA3PlayerPowers.h)
{ "CC3HordeContain", 64, 32 }, // Command & Conquer 3, Kane's Wrath an infantry squad (CC3Horde.h)
{ "CC3HordeMemberUpdate", 256, 64 }, // Command & Conquer 3, Kane's Wrath a squad's member (CC3Horde.h)
{ "CC3HordeTransportContain", 32, 16 }, // Command & Conquer 3, Kane's Wrath a transport that takes squads (CC3HordeTransportContain.h)
{ "CC3HordeGarrisonContain", 64, 32 }, // Command & Conquer 3, Kane's Wrath a building squads garrison (CC3HordeGarrisonContain.h)
{ "CC3CaptureBehavior", 16, 16 }, // Command & Conquer 3, Kane's Wrath what a building does for whoever takes it (CC3CaptureBehavior.h)
{ "RA3BridgeBuilderBehavior", 16, 16 }, // Red Alert 3 a bridge's shell: its parts (RA3BridgeBuilderBehavior.h)
{ "CC3SuppressionUpdate", 256, 64 }, // Command & Conquer 3, Kane's Wrath infantry pinned down by fire (CC3SuppressionUpdate.h)
{ "CC3FindCoverBehavior", 256, 64 }, // Command & Conquer 3, Kane's Wrath infantry in cover (CC3FindCoverBehavior.h)
{ "CC3ActiveBody", 1024, 64 }, // Command & Conquer 3 (CC3ActiveBody.h)
{ "CC3ImmortalBody", 128, 64 }, // Command & Conquer 3 (CC3ImmortalBody.h)
{ "CC3HighlanderBody", 32, 32 }, // Command & Conquer 3 (CC3HighlanderBody.h)
{ "CC3SlowDeathBehavior", 1400, 256 }, // Command & Conquer 3 (CC3SlowDeathBehavior.h)
{ "CC3FXListBehavior", 512, 64 }, // Command & Conquer 3 (CC3FXListBehavior.h)
{ "CC3FireWeaponWhenDeadBehavior", 512, 64 }, // Command & Conquer 3 (CC3FireWeaponWhenDeadBehavior.h)
{ "CC3AutoHealBehavior", 512, 128 }, // Command & Conquer 3 (CC3AutoHealBehavior.h)
{ "CC3DestroyDie", 1024, 32 }, // Command & Conquer 3 (CC3DestroyDie.h)
{ "CC3CrushDie", 512, 32 }, // Command & Conquer 3 (CC3CrushDie.h)
{ "CC3CreateObjectDie", 256, 32 }, // Command & Conquer 3 (CC3CreateObjectDie.h)
{ "CC3LifetimeUpdate", 128, 32 }, // Command & Conquer 3 (CC3LifetimeUpdate.h)
{ "CC3PhysicsBehavior", 600, 64 }, // Command & Conquer 3 (CC3PhysicsBehavior.h)
{ "CC3SquishCollide", 512, 64 }, // Command & Conquer 3 (CC3SquishCollide.h)
{ "CC3AIUpdateInterface", 600, 64 }, // Command & Conquer 3 (CC3AIUpdateInterface.h)
{ "CC3JetAIUpdate", 64, 32 }, // Command & Conquer 3 (CC3JetAIUpdate.h)
{ "CC3SpecialPowerDispatchSpecialPower", 64, 32 }, // Command & Conquer 3 (CC3SpecialPowerDispatchSpecialPower.h)
{ "CC3HordeDispatchSpecialPowerModule", 128, 64 }, // Command & Conquer 3 (CC3HordeDispatchSpecialPowerModule.h)
{ "CC3TemporaryOwnerSpecialPowerModule", 16, 16 }, // Command & Conquer 3 (CC3TemporaryOwnerSpecialPowerModule.h)
{ "CC3StoreObjectsSpecialPower", 32, 16 }, // Command & Conquer 3 (CC3StoreObjectsSpecialPower.h)
{ "CC3OCLSpecialPower", 64, 32 }, // Command & Conquer 3 (CC3OCLSpecialPower.h)
{ "RA3OCLMonitorSpecialAbilityUpdate", 16, 16 }, // (RA3OCLMonitorSpecialAbilityUpdate.h)
{ "CC3OCLMonitorSpecialAbilityUpdate", 32, 16 }, // Command & Conquer 3 (CC3OCLMonitorSpecialAbilityUpdate.h)
{ "RA3RadarJamSpecialPower", 16, 16 }, // (RA3RadarJamSpecialPower.h)
{ "RA3RadarScanMapSpecialAbilityUpdate", 16, 16 }, // (RA3RadarScanMapSpecialAbilityUpdate.h)
{ "CC3RadarScanMapSpecialAbilityUpdate", 32, 16 }, // Command & Conquer 3 (CC3RadarScanMapSpecialAbilityUpdate.h)
{ "CC3RadarJamSpecialPower", 32, 16 }, // (CC3RadarJamSpecialPower.h)
{ "RA3RadarHackSpecialPower", 16, 16 }, // (RA3RadarHackSpecialPower.h)
{ "CC3RadarHackSpecialPower", 32, 16 }, // (CC3RadarHackSpecialPower.h)
{ "CC3StrafeAreaUpdate", 32, 16 }, // Command & Conquer 3 (CC3StrafeAreaUpdate.h)
{ "CC3TransportHelicopterAIUpdate", 32, 16 }, // Command & Conquer 3 (CC3TransportHelicopterAIUpdate.h)
{ "CC3TakeoffOrLandingState", 32, 16 }, // Command & Conquer 3 (CC3TransportHelicopterAIUpdate.cpp)
{ "CC3EvacuateState", 32, 16 }, // Command & Conquer 3 (CC3TransportHelicopterAIUpdate.cpp)
{ "CC3WaitForUnitsToExitState", 32, 16 }, // Command & Conquer 3 (CC3TransportHelicopterAIUpdate.cpp)
{ "CC3HeadOffMapState", 32, 16 }, // Command & Conquer 3 (CC3TransportHelicopterAIUpdate.cpp)
{ "CC3MoveToPositionAndEnterState", 64, 32 }, // Command & Conquer 3 (CC3AIUpdateInterface.cpp)
{ "RA3CloneStoredObjectsSpecialPower", 16, 16 }, // (RA3CloneStoredObjectsSpecialPower.h)
{ "CC3CloneStoredObjectsSpecialPower", 16, 16 }, // Command & Conquer 3 (CC3CloneStoredObjectsSpecialPower.h)
{ "RA3TeleportToCasterSpecialPower", 16, 16 }, // Red Alert 3 (RA3TeleportToCasterSpecialPower.h)
{ "CC3TeleportToCasterSpecialPower", 16, 16 }, // Command & Conquer 3 (CC3TeleportToCasterSpecialPower.h)
{ "RA3GrantUpgradeAreaSpecialPower", 16, 16 }, // (RA3GrantUpgradeAreaSpecialPower.h)
{ "CC3GrantUpgradeAreaSpecialPower", 16, 16 }, // (CC3CloakModules.h)
{ "CC3StealthUpgrade", 256, 128 }, // (CC3CloakModules.h)
{ "RA3ReplaceSelfUpgrade", 16, 16 }, // (RA3ReplaceSelfUpgrade.h)
{ "RA3GiveOrRestoreUpgradeSpecialPower", 16, 16 }, // (RA3ReplaceSelfUpgrade.h)
{ "CC3ReplaceSelfUpgrade", 16, 16 }, // (CC3ReplaceSelfUpgrade.h)
{ "CC3GiveOrRestoreUpgradeSpecialPower", 16, 16 }, // (CC3ReplaceSelfUpgrade.h)
{ "RA3GrantUpgradeCreate", 32, 32 }, // (RA3UpgradeGrantModules.h)
{ "RA3UpgradeDie", 32, 32 }, // (RA3UpgradeGrantModules.h)
{ "RA3RemoveUpgradeUpgrade", 32, 32 }, // (RA3UpgradeGrantModules.h)
{ "RA3ReturnToDockSpecialPower", 32, 32 }, // (RA3ReturnToDockSpecialPower.h)
{ "CC3GrantUpgradeCreate", 32, 32 }, // (CC3UpgradeGrantModules.h)
{ "CC3UpgradeDie", 32, 32 }, // (CC3UpgradeGrantModules.h)
{ "CC3RemoveUpgradeUpgrade", 32, 32 }, // (CC3UpgradeGrantModules.h)
{ "CC3ReturnToDockSpecialPower", 32, 32 }, // (CC3ReturnToDockSpecialPower.h)
{ "RA3CombineSpecialPower", 16, 16 }, // Red Alert 3 (RA3CombineSpecialPower.h)
{ "RA3UncombineSpecialPower", 32, 32 }, // Red Alert 3 (RA3CombineSpecialPower.h)
{ "CC3CombineSpecialPowerModule", 32, 32 }, // Command & Conquer 3 (CC3CombineSpecialPowerModule.h)
{ "CC3UncombineSpecialPowerModule", 64, 32 }, // Command & Conquer 3 (CC3CombineSpecialPowerModule.h)
{ "RA3UnitCombinedState", 32, 32 }, // root 81 and its child's 1 and 0 (RA3FsmTable.cpp)
{ "RA3CombinedMoveState", 32, 32 },
{ "RA3CombinedIdleState", 32, 32 },
{ "RA3TemporaryOwnerSpecialPower", 16, 16 }, // Red Alert 3 mind control (RA3TemporaryOwnerSpecialPower.h)
{ "CC3MoveToPositionAndEvacuateSpecialPower", 32, 16 }, // Command & Conquer 3 (CC3MoveToPositionAndEvacuateSpecialPower.h)
{ "CC3CreateAndEnterObjectSpecialPower", 128, 64 }, // Command & Conquer 3 (CC3CreateAndEnterObjectSpecialPower.h)
{ "CC3UnpauseSpecialPowerUpgrade", 32, 32 }, // Command & Conquer 3 (CC3UnpauseSpecialPowerUpgrade.h)
{ "CC3TiberiumCrystalBehavior", 4096, 512 }, // Command & Conquer 3 (CC3TiberiumCrystalBehavior.h)
{ "CC3TiberiumFieldBehavior", 32, 16 }, // Command & Conquer 3 (CC3TiberiumFieldBehavior.h)
{ "CC3SupplyTruckAIUpdate", 64, 32 }, // Command & Conquer 3 (CC3SupplyTruckAIUpdate.h)
{ "RA3DeployStyleAIUpdate", 16, 16 }, // (RA3DeployStyleAIUpdate.h)
{ "CC3DeployStyleAIUpdate", 32, 32 }, // Command & Conquer 3 (CC3DeployStyleAIUpdate.h)
{ "CC3DeployState", 32, 32 },
{ "CC3UnDeployState", 32, 32 },
{ "CC3AttackDeployMachine", 32, 32 },
{ "CC3SupplyCenterDockUpdate", 32, 16 }, // Command & Conquer 3 (CC3SupplyCenterDockUpdate.h)
{ "CC3ShieldBody", 16, 16 }, // Command & Conquer 3, Kane's Wrath the Scrin's force field (CC3ShieldBody.h)
{ "CC3ShieldBodyUpdate", 16, 16 }, // Command & Conquer 3, Kane's Wrath the force field's status and recharge (CC3ShieldBody.h)
{ "CC3TunnelContain", 32, 16 }, // Command & Conquer 3, Kane's Wrath a subway station (CC3TunnelContain.h)
{ "CC3DistributedMoney", 64, 32 }, // Command & Conquer 3, Kane's Wrath a refinery's, a silo's storage (CC3DistributedMoney.h)
{ "W3DTruckDraw", 128, 32 },
{ "W3DTankTruckDraw", 32, 16 },
{ "W3DTreeTextureClass", 4, 4 },
{ "DefaultSpecialPower", 32, 32 },
{ "OCLSpecialPower", 96, 32 },
{ "FireWeaponPower", 32, 32 },
{ "DemoralizeSpecialPower", 16, 16 },
{ "CashHackSpecialPower", 32, 32 },
{ "CommandSetUpgrade", 32, 32 },
{ "PassengersFireUpgrade", 32, 32 },
{ "GrantUpgradeCreate", 256, 32 },
{ "GrantScienceUpgrade", 256, 32 },
{ "ReplaceObjectUpgrade", 32, 32 },
{ "ModelConditionUpgrade", 32, 32 },
{ "SpyVisionSpecialPower", 256, 32 },
{ "StealthDetectorUpdate", 256, 32 },
{ "StealthUpdate", 512, 128 },
{ "StealthUpgrade", 256, 32 },
{ "StatusBitsUpgrade", 128, 128 },
{ "SubObjectsUpgrade", 128, 128 },
{ "ExperienceScalarUpgrade", 256, 128 },
{ "MaxHealthUpgrade", 128, 128 },
{ "WeaponBonusUpgrade", 128, 64 },
{ "StickyBombUpdate", 64, 32 },
{ "FireOCLAfterWeaponCooldownUpdate", 64, 32 },
{ "HijackerUpdate", 64, 32 },
{ "ChinaMinesUpgrade", 64, 32 },
{ "PowerPlantUpdate", 48, 16 },
{ "PowerPlantUpgrade", 48, 16 },
{ "DefectorSpecialPower", 16, 16 },
{ "CheckpointUpdate", 16, 16 },
{ "MobNexusContain", 128, 32 },
{ "MobMemberSlavedUpdate", 64, 32 },
{ "EMPUpdate", 64, 32 },
{ "LeafletDropBehavior", 64, 32 },
{ "Overridable", 32, 32 },
{ "W3DGameWindow", 700, 256 },
{ "GameWindowDummy", 700, 256 },
{ "SuccessState", 32, 32 },
{ "FailureState", 32, 32 },
{ "ContinueState", 32, 32 },
{ "SleepState", 32, 32 },
{ "AIDockWaitForClearanceState", 256, 32 },
{ "AIDockProcessDockState", 256, 32 },
{ "AIGuardInnerState", 32, 32 },
{ "AIGuardIdleState", 32, 32 },
{ "AIGuardOuterState", 32, 32 },
{ "AIGuardReturnState", 32, 32 },
{ "AIGuardPickUpCrateState", 32, 32 },
{ "AIGuardAttackAggressorState", 32, 32 },
{ "AIGuardRetaliateInnerState", 32, 32 },
{ "AIGuardRetaliateIdleState", 32, 32 },
{ "AIGuardRetaliateOuterState", 32, 32 },
{ "AIGuardRetaliateReturnState", 32, 32 },
{ "AIGuardRetaliatePickUpCrateState", 32, 32 },
{ "AIGuardRetaliateAttackAggressorState", 32, 32 },
{ "AITNGuardInnerState", 32, 32 },
{ "AITNGuardIdleState", 32, 32 },
{ "AITNGuardOuterState", 32, 32 },
{ "AITNGuardReturnState", 32, 32 },
{ "AITNGuardPickUpCrateState", 32, 32 },
{ "AITNGuardAttackAggressorState", 32, 32 },
{ "AIIdleState", 2400, 32 },
{ "AIRappelState", 600, 32 },
{ "AIBusyState", 600, 32 },
{ "AIWaitState", 600, 32 },
{ "AIAttackState", 4096, 32 },
{ "AIAttackSquadState", 600, 32 },
{ "AIDeadState", 600, 32 },
{ "AIDockState", 600, 32 },
{ "AIExitState", 600, 32 },
{ "AIExitInstantlyState", 600, 32 },
{ "AIGuardState", 600, 32 },
{ "AIGuardRetaliateState", 600, 32 },
{ "AITunnelNetworkGuardState", 600, 32 },
{ "AIHuntState", 600, 32 },
{ "AIAttackAreaState", 600, 32 },
{ "AIFaceState", 1200, 32 },
{ "ApproachState", 600, 32 },
{ "DeliveringState", 600, 32 },
{ "ConsiderNewApproachState", 600, 32 },
{ "RecoverFromOffMapState", 600, 32 },
{ "HeadOffMapState", 600, 32 },
{ "CleanUpState", 600, 32 },
{ "HackInternetState", 600, 32 },
{ "PackingState", 600, 32 },
{ "UnpackingState", 600, 32 },
{ "SupplyTruckWantsToPickUpOrDeliverBoxesState", 600, 32 },
{ "RegroupingState", 600, 32 },
{ "DockingState", 600, 32 },
{ "ChinookEvacuateState", 32, 32 },
{ "ChinookHeadOffMapState", 32, 32 },
{ "ChinookTakeoffOrLandingState", 32, 32 },
{ "ChinookCombatDropState", 32, 32 },
{ "DozerActionPickActionPosState", 256, 32 },
{ "DozerActionMoveToActionPosState", 256, 32 },
{ "DozerActionDoActionState", 256, 32 },
{ "DozerPrimaryIdleState", 256, 32 },
{ "DozerActionState", 256, 32 },
{ "DozerPrimaryGoingHomeState", 256, 32 },
{ "JetAwaitingRunwayState", 64, 32 },
{ "JetOrHeliCirclingDeadAirfieldState", 64, 32 },
{ "HeliTakeoffOrLandingState", 64, 32 },
{ "JetOrHeliParkOrientState", 64, 32 },
{ "JetOrHeliReloadAmmoState", 64, 32 },
{ "SupplyTruckBusyState", 600, 32 },
{ "SupplyTruckIdleState", 600, 32 },
{ "ActAsDozerState", 600, 32 },
{ "ActAsSupplyTruckState", 600, 32 },
{ "AIDockApproachState", 256, 32 },
{ "AIDockAdvancePositionState", 256, 32 },
{ "AIDockMoveToEntryState", 256, 32 },
{ "AIDockMoveToDockState", 256, 32 },
{ "AIDockMoveToExitState", 256, 32 },
{ "AIDockMoveToRallyState", 256, 32 },
{ "AIMoveToState", 600, 32 },
{ "AIMoveOutOfTheWayState", 600, 32 },
{ "AIMoveAndTightenState", 600, 32 },
{ "AIMoveAwayFromRepulsorsState", 600, 32 },
{ "AIAttackApproachTargetState", 96, 32 },
{ "AIAttackPursueTargetState", 96, 32 },
{ "AIAttackAimAtTargetState", 96, 32 },
{ "AIAttackFireWeaponState", 256, 32 },
{ "AIPickUpCrateState", 4096, 32 },
{ "AIFollowWaypointPathState", 1200, 32 },
{ "AIFollowWaypointPathExactState", 1200, 32 },
{ "AIWanderInPlaceState", 600, 32 },
{ "AIFollowPathState", 1200, 32 },
{ "AIMoveAndEvacuateState", 1200, 32 },
{ "AIMoveAndDeleteState", 600, 32 },
{ "AIEnterState", 600, 32 },
{ "JetOrHeliReturningToDeadAirfieldState", 64, 32 },
{ "JetOrHeliReturnForLandingState", 64, 32 },
{ "TurretAIIdleState", 600, 32 },
{ "TurretAIIdleScanState", 600, 32 },
{ "TurretAIAimTurretState", 600, 32 },
{ "TurretAIRecenterTurretState", 600, 32 },
{ "TurretAIHoldTurretState", 600, 32 },
{ "JetOrHeliTaxiState", 64, 32 },
{ "JetTakeoffOrLandingState", 64, 32 },
{ "JetPauseBeforeTakeoffState", 64, 32 },
{ "AIAttackMoveToState", 600, 32 },
{ "AIAttackFollowWaypointPathState", 1200, 32 },
{ "AIWanderState", 600, 32 },
{ "AIPanicState", 600, 32 },
{ "ChinookMoveToBldgState", 32, 32 },
{ "ChinookRecordCreationState", 32, 32 },
{ "ScienceInfo", 96, 32 },
{ "RankInfo", 32, 32 },
{ "FireWeaponNugget", 32, 32 },
{ "AttackNugget", 32, 32 },
{ "DeliverPayloadNugget", 48, 32 },
{ "ApplyRandomForceNugget", 32, 32 },
{ "GenericObjectCreationNugget", 632, 32 },
{ "SoundFXNugget", 320, 32 },
{ "TracerFXNugget", 32, 32 },
{ "RayEffectFXNugget", 32, 32 },
{ "LightPulseFXNugget", 68, 32 },
{ "ViewShakeFXNugget", 140, 32 },
{ "TerrainScorchFXNugget", 48, 32 },
{ "ParticleSystemFXNugget", 832, 32 },
{ "FXListAtBonePosFXNugget", 32, 32 },
{ "Squad", 256, 32 },
{ "BuildListInfo", 400, 64 },
{ "ScriptGroup", 128, 32 },
{ "OrCondition", 1024, 256 },
{ "ScriptAction", 2600, 512 },
{ "Script", 1024, 256 },
{ "Parameter", 8192, 1024 },
{ "Condition", 2048, 256 },
{ "Template", 32, 32 },
{ "ScriptList", 32, 32 },
{ "AttackPriorityInfo", 32, 32 },
{ "SequentialScript", 32, 32 },
{ "Win32LocalFile", 1024, 256 },
{ "StdLocalFile", 1024, 256 },
{ "RAMFile", 32, 32 },
{ "BattlePlanBonuses", 32, 32 },
{ "KindOfPercentProductionChange", 32, 32 },
{ "UserParser", 4096, 256 },
{ "XferBlockData", 32, 32 },
{ "EvaCheckInfo", 52, 16 },
{ "SuperweaponInfo", 32, 32 },
{ "NamedTimerInfo", 32, 32 },
{ "PopupMessageData", 32, 32 },
{ "FloatingTextData", 32, 32 },
{ "MapObject", 5000, 1024 },
{ "Waypoint", 1024, 32 },
{ "PolygonTrigger", 64, 64 },
{ "Bridge", 32, 32 },
{ "Mapping", 384, 64 },
{ "OutputChunk", 32, 32 },
{ "InputChunk", 32, 32 },
{ "AnimateWindow", 32, 32 },
{ "GameFont", 32, 32 },
{ "NetCommandRef", 256, 32 },
{ "GameMessageArgument", 1024, 256 },
{ "GameMessageParserArgumentType", 32, 32 },
{ "GameMessageParser", 32, 32 },
{ "WeaponBonusSet", 96, 32 },
{ "Campaign", 32, 32 },
{ "Mission", 88, 32 },
{ "ModalWindow", 32, 32 },
{ "AISideInfo", 32, 32 },
{ "AISideBuildList", 32, 32 },
{ "MetaMapRec", 256, 32 },
{ "TransportStatus", 32, 32 },
{ "Anim2DTemplate", 32, 32 },
{ "ObjectTypes", 32, 32 },
{ "NetCommandList", 512, 32 },
{ "RA3TurretAI", 256, 32 },
{ "RA3TurretStateMachine", 128, 32 },
{ "RA3TurretAIIdleState", 600, 32 },
{ "RA3TurretAIIdleScanState", 600, 32 },
{ "RA3TurretAIAimTurretState", 600, 32 },
{ "RA3TurretAIRecenterTurretState", 600, 32 },
{ "RA3TurretAIHoldTurretState", 600, 32 },
{ "RA3TurretAIBusyState", 600, 32 },
{ "RA3TurretAIBusyFireState", 600, 32 }, { "RA3TurretAIFireState", 256, 32 },
{ "RA3TurretAIData", 256, 32 },
{ "TurretAIData", 256, 32 },
{ "NetCommandMsg", 32, 32 },
{ "NetGameCommandMsg", 64, 32 },
{ "NetAckBothCommandMsg", 32, 32 },
{ "NetAckStage1CommandMsg", 32, 32 },
{ "NetAckStage2CommandMsg", 32, 32 },
{ "NetFrameCommandMsg", 32, 32 },
{ "NetPlayerLeaveCommandMsg", 32, 32 },
{ "NetRunAheadMetricsCommandMsg", 32, 32 },
{ "NetRunAheadCommandMsg", 32, 32 },
{ "NetDestroyPlayerCommandMsg", 32, 32 },
{ "NetDisconnectFrameCommandMsg", 32, 32 },
{ "NetDisconnectScreenOffCommandMsg", 32, 32 },
{ "NetFrameResendRequestCommandMsg", 32, 32 },
{ "NetKeepAliveCommandMsg", 32, 32 },
{ "NetDisconnectKeepAliveCommandMsg", 32, 32 },
{ "NetDisconnectPlayerCommandMsg", 32, 32 },
{ "NetPacketRouterQueryCommandMsg", 32, 32 },
{ "NetPacketRouterAckCommandMsg", 32, 32 },
{ "NetDisconnectChatCommandMsg", 32, 32 },
{ "NetChatCommandMsg", 32, 32 },
{ "NetDisconnectVoteCommandMsg", 32, 32 },
{ "NetProgressCommandMsg", 32, 32 },
{ "NetLoadCompleteCommandMsg", 32, 32 },
{ "NetTimeOutGameStartCommandMsg", 32, 32 },
{ "NetWrapperCommandMsg", 32, 32 },
{ "NetFileCommandMsg", 32, 32 },
{ "NetFileAnnounceCommandMsg", 32, 32 },
{ "NetFileProgressCommandMsg", 32, 32 },
{ "NetCommandWrapperListNode", 32, 32 },
{ "NetCommandWrapperList", 32, 32 },
{ "Connection", 32, 32 },
{ "User", 32, 32 },
{ "FrameDataManager", 32, 32 },
{ "DrawableIconInfo", 32, 32 },
{ "TintEnvelope", 128, 32 },
{ "DynamicAudioEventRTS", 4000, 256 },
{ "DrawableLocoInfo", 128, 32 },
{ "W3DPrototypeClass", 512, 256 },
{ "EnumeratedIP", 32, 32 },
{ "WaterTransparencySetting", 4, 4 },
{ "WeatherSetting", 4, 4 },
{ "BoxPrototypeClass", 128, 128 },
{ "SpherePrototypeClass", 32, 32 },
{ "SoundRenderObjPrototypeClass", 32, 32 },
{ "RingPrototypeClass", 32, 32 },
{ "PrimitivePrototypeClass", 8192, 32 },
{ "HModelPrototypeClass", 256, 32 },
{ "ParticleEmitterPrototypeClass", 32, 32 },
{ "NullPrototypeClass", 32, 32 },
{ "HLodPrototypeClass", 700, 128 },
{ "HLodDefClass", 700, 128 },
{ "DistLODPrototypeClass", 32, 32 },
{ "DazzlePrototypeClass", 32, 32 },
{ "CollectionPrototypeClass", 32, 32 },
{ "BoxPrototypeClass", 256, 32 },
{ "AggregatePrototypeClass", 32, 32 },
{ "OBBoxRenderObjClass", 512, 128 },
{ "AABoxRenderObjClass", 32, 32 },
{ "VertexMaterialClass", 6000, 2048 },
{ "TextureClass", 1200, 256 },
{ "CloudMapTerrainTextureClass", 4, 4 },
{ "ScorchTextureClass", 4, 4 },
{ "LightMapTerrainTextureClass", 4, 4 },
{ "AlphaEdgeTextureClass", 4, 4 },
{ "AlphaTerrainTextureClass", 4, 4 },
{ "TerrainTextureClass", 4, 4 },
{ "MeshClass", 14000, 2000 },
{ "HTreeClass", 2048, 512 },
{ "HLodClass", 2048, 512 },
{ "MeshModelClass", 8192, 32 },
{ "ShareBufferClass", 32768, 1024 },
{ "AABTreeClass", 300, 128 },
{ "MotionChannelClass", 16384, 32 },
{ "BitChannelClass", 84, 32 },
{ "TimeCodedMotionChannelClass", 116, 32 },
{ "AdaptiveDeltaMotionChannelClass", 32, 32 },
{ "TimeCodedBitChannelClass", 32, 32 },
{ "UVBufferClass", 8192, 32 },
{ "TexBufferClass", 384, 128 },
{ "MatBufferClass", 256, 128 },
{ "MatrixMapperClass", 32, 32 },
{ "ScaleTextureMapperClass", 32, 32 },
{ "LinearOffsetTextureMapperClass", 96, 32 },
{ "GridTextureMapperClass", 32, 32 },
{ "RotateTextureMapperClass", 32, 32 },
{ "SineLinearOffsetTextureMapperClass", 32, 32 },
{ "StepLinearOffsetTextureMapperClass", 32, 32 },
{ "ZigZagLinearOffsetTextureMapperClass", 32, 32 },
{ "ClassicEnvironmentMapperClass", 32, 32 },
{ "EnvironmentMapperClass", 256, 32 },
{ "EdgeMapperClass", 32, 32 },
{ "WSClassicEnvironmentMapperClass", 32, 32 },
{ "WSEnvironmentMapperClass", 32, 32 },
{ "GridClassicEnvironmentMapperClass", 32, 32 },
{ "GridEnvironmentMapperClass", 32, 32 },
{ "ScreenMapperClass", 32, 32 },
{ "RandomTextureMapperClass", 32, 32 },
{ "BumpEnvTextureMapperClass", 32, 32 },
{ "MeshLoadContextClass", 4, 4 },
{ "MaterialInfoClass", 8192, 32 },
{ "MeshMatDescClass", 8192, 32 },
{ "TextureLoadTaskClass", 256, 32 },
{ "SortingNodeStruct", 288, 32 },
{ "ProxyArrayClass", 32, 32 },
{ "Line3DClass", 8, 8 },
{ "Render2DClass", 64, 32 },
{ "SurfaceClass", 128, 32 },
{ "FontCharsClassCharDataStruct", 1024, 32 },
{ "FVFInfoClass", 152, 64 },
{ "TerrainTracksRenderObjClass", 128, 32 },
{ "DynamicIBAccessClass", 32, 32 },
{ "GfxIndexBufferClass", 128, 32 },
{ "SortingIndexBufferClass", 32, 32 },
{ "GfxVertexBufferClass", 128, 32 },
{ "SortingVertexBufferClass", 32, 32 },
{ "DynGFXMATERIAL", 8192, 32 },
{ "DynamicMatrix3D", 512, 32 },
{ "MeshGeometryClass", 32, 32 },
{ "DynamicMeshModel", 32, 32 },
{ "GapFillerClass", 32, 32 },
{ "FontCharsClass", 64, 32 },
{ "ThumbnailManagerClass", 32, 32 },
{ "SmudgeSet", 32, 32 },
{ "Smudge", 128, 32 },
{ "RA3AnimalAIUpdate", 64, 32 },
{ "RA3RunOffMapBehavior", 64, 32 },
{ "RA3SetLocomotorSpeedUpdate", 64, 32 },
{ "RA3AddToLiftSpecialPower", 32, 32 },
{ "RA3FlingStoredSpecialPower", 32, 32 },
{ "RA3LureObjectsUpdate", 32, 32 },
{ "RA3AddToLureSpecialPower", 32, 32 },
{ "RA3ReactionFXOnDamage", 32, 32 },
{ "RA3GateOpenAndCloseBehavior", 32, 32 },
{ "RA3EnableDynamicsCollide", 64, 32 },
{ "RA3DamageDynamicsCollide", 32, 16 },
{ "RA3AudioDynamicsCollide", 32, 16 },
{ "RA3AttributeCrateCollide", 32, 32 },
{ "RA3SpawnCrateUpdate", 16, 16 },
{ "RA3DistributeEnergyBehavior", 16, 16 },
{ "RA3EnergyDisablingBehavior", 16, 16 },
{ "RA3SelectiveVisibilityBehavior", 32, 32 },
{ "RA3UnitVisionBehavior", 16, 16 },
{ "RA3AudioLoopUpgrade", 32, 32 },
{ "RA3ActivatePowerOnCreate", 16, 16 },
{ "RA3ProjectileUpdate", 128, 32 },
{ "RA3PhysicsBehavior", 600, 32 },
{ "RA3ActiveBody", 1024, 32 },
{ "RA3PropBody", 1024, 32 },
{ "RA3ManagedActiveBody", 64, 32 },
{ "RA3ImmortalBody", 128, 64 },
{ "RA3ManagerBody", 16, 16 },
{ "RA3ManagedImmortalBody", 64, 32 },
{ "RA3HighlanderBody", 32, 32 },
{ "RA3SpecialPowerModule", 512, 64 },
{ "RA3ActivateModuleSpecialPower", 16, 16 },
{ "RA3ReturnToProducerSpecialPower", 64, 32 },
{ "RA3RecallUnitsSpecialPower", 32, 16 },
{ "RA3OCLSpecialPower", 96, 32 },
{ "RA3DestroyDie", 1024, 32 },
{ "RA3CrushDie", 512, 32 },
{ "RA3CreateObjectDie", 1024, 32 },
{ "RA3FireWeaponWhenDeadBehavior", 128, 64 },
{ "RA3SlowDeathBehavior", 1400, 256 },
{ "RA3ShipSlowDeathBehavior", 32, 16 },
{ "RA3AutoHealBehavior", 512, 128 },
{ "RA3LifetimeUpdate", 64, 32 },
{ "RA3ToppleUpdate", 256, 128 },
{ "RA3StealthDetectorUpdate", 128, 32 },
{ "RA3AutoDepositUpdate", 128, 32 },
{ "RA3SuppressionUpdate", 256, 64 },
{ "RA3CommandSetUpgrade", 32, 32 },
{ "RA3ObjectCreationUpgrade", 196, 32 },
{ "RA3ArmorUpgrade", 512, 128 },
{ "RA3PowerUpgrade", 48, 16 },
{ "RA3HealCrateCollide", 32, 32 },
{ "RA3MoneyCrateCollide", 48, 16 },
{ "RA3VeterancyCrateCollide", 32, 32 },
{ "RA3UnitCrateCollide", 32, 32 },
{ "RA3SalvageCrateCollide", 32, 32 },
{ "RA3OpenContain", 256, 64 },
{ "RA3TransportContain", 256, 64 },
{ "RA3GarrisonContain", 512, 64 },
{ "RA3ContestableGarrisonContain", 512, 64 },
{ "RA3HordeContain", 128, 32 },
{ "RA3ProductionEntry", 256, 64 },
{ "RA3ProductionUpdate", 256, 64 },
{ "RA3QueueProductionExitUpdate", 256, 64 },
{ "RA3ParkingPlaceBehavior", 128, 32 },
{ "RA3SpawnBehavior", 128, 32 },
{ "RA3OreMinerBehavior", 32, 16 },
{ "RA3AIUpdateInterface", 600, 32 },
{ "RA3JetAIUpdate", 64, 32 },
{ "RA3JetAwaitingRunwayState", 64, 32 },
{ "RA3JetCirclingDeadAirfieldState", 64, 32 },
{ "RA3JetReturningToDeadAirfieldState", 64, 32 },
{ "RA3JetTaxiState", 64, 32 },
{ "RA3JetTakeoffOrLandingState", 64, 32 },
{ "RA3HeliTakeoffOrLandingState", 64, 32 },
{ "RA3JetPauseBeforeTakeoffState", 64, 32 },
{ "RA3JetReloadAmmoState", 64, 32 },
{ "RA3JetReturnForLandingState", 64, 32 },
{ "RA3JetAIStateMachine", 64, 32 },
{ "RA3HeliAIStateMachine", 64, 32 },
{ "CC3LandHereState", 32, 32 },
{ "RA3FreefallUpdate", 128, 32 },
{ "RA3HeightDieUpdate", 32, 32 },
{ "RA3StoreTemplateIDBehavior", 16, 16 },
{ "RA3ReplaceDrawModuleBehavior", 32, 16 },
{ "RA3StructurePlacementBehavior", 32, 16 },
{ "RA3SwitchLocomotorUpdate", 32, 16 },
{ "RA3TimedOpacityUpdate", 32, 16 },
{ "RA3PlayerUpgradeSpecialPower", 32, 16 },
{ "RA3GiveProductionBonusSpecialPower", 16, 16 },
{ "RA3DynamicsUpdate", 128, 32 },
{ "RA3PlayerPowerManagerBehavior", 64, 32 },
{ "RA3LUAEventListBehavior", 64, 32 },
{ "RA3BuildingBehavior", 64, 32 },
{ "RA3SubStructureBehavior", 32, 16 },
{ "RA3SubStructureStorageBehavior", 32, 16 },
{ "RA3ProductionUpdateInfo", 32, 16 },
{ "RA3TrackDamage", 32, 16 },
{ "RA3TrackIncomingWeaponFireBehavior", 32, 16 },
{ "RA3InvisibilityBehaviorModule", 16, 16 },
{ "RA3CaptureSpecialAbilityUpdate", 16, 16 },
{ "RA3ObjectSMCHelper", 256, 64 },
{ "RA3ObjectDefectionHelper", 256, 64 },
{ "RA3DynamicsDraw", 256, 64 },
{ "RA3HordeAIUpdate", 16, 16 },
{ "RA3SpecialPowerAssistResponseBehavior", 128, 32 },
{ "RA3LocomotorTemplate", 256, 64 },
{ "RA3Locomotor", 1024, 256 },
{ "RA3EvaCheckInfo", 256, 64 },
{ "RA3Bridge", 16, 8 },
{ "RA3Path", 256, 16 },
{ "SageAIStateMachine", 600, 32 },
{ "SageAIAttackMoveStateMachine", 2048, 32 },
{ "SageAIIdleState", 2400, 32 },
{ "SageAIBusyState", 600, 32 },
{ "SageAIMoveToState", 600, 32 },
{ "SageAIMoveOutOfTheWayState", 600, 32 },
{ "SageAIMoveAndTightenState", 600, 32 },
{ "SageAIMoveAwayFromRepulsorsState", 600, 32 },
{ "SageAIMoveAwayPanicState", 600, 32 },
{ "SageAIFearState", 600, 32 },
{ "SageAIPickUpCrateState", 4096, 32 },
{ "SageAIAttackMoveToState", 600, 32 },
{ "SageAIFollowWaypointPathState", 1200, 32 },
{ "SageAIFollowWaypointPathExactState", 1200, 32 },
{ "SageAIAttackFollowWaypointPathState", 1200, 32 },
{ "SageAIWanderState", 600, 32 },
{ "SageAIWanderInPlaceState", 600, 32 },
{ "SageAIPanicState", 600, 32 },
{ "SageAIFollowPathState", 1200, 32 },
{ "SageAIMoveAndEvacuateState", 1200, 32 },
{ "SageAIMoveAndDeleteState", 600, 32 },
{ "SageAIWaitState", 600, 32 },
{ "SageAIAttackFireWeaponState", 256, 32 },
{ "SageAIDeadState", 600, 32 },
{ "SageAIEnterState", 600, 32 }, { "SageAIMoveToAndEnterState", 64, 32 },
{ "SageAIExitState", 600, 32 },
{ "SageAIFaceState", 1200, 32 },
{ "SageAIDockMachinePool", 256, 32 },
{ "SageAIDockApproachState", 256, 32 },
{ "SageAIDockWaitForClearanceState", 256, 32 },
{ "SageAIDockAdvancePositionState", 256, 32 },
{ "SageAIDockMoveToEntryState", 256, 32 },
{ "SageAIDockMoveToDockState", 256, 32 },
{ "SageAIDockMoveToRallyState", 256, 32 },
{ "SageAIDockProcessDockState", 256, 32 },
{ "SageAIDockMoveToExitState", 256, 32 },
{ "SageAIGuardMachinePool", 32, 32 },
{ "SageAIGuardInnerState", 32, 32 },
{ "SageAIGuardIdleState", 32, 32 },
{ "SageAIGuardOuterState", 32, 32 },
{ "SageAIGuardReturnState", 32, 32 },
{ "SageAIGuardPickUpCrateState", 32, 32 },
{ "SageAIGuardAttackAggressorState", 32, 32 },
{ "SageAIGuardRetaliateMachinePool", 32, 32 },
{ "SageAIGuardRetaliateInnerState", 32, 32 },
{ "SageAIGuardRetaliateIdleState", 32, 32 },
{ "SageAIGuardRetaliateOuterState", 32, 32 },
{ "SageAIGuardRetaliateReturnState", 32, 32 },
{ "SageAIGuardRetaliatePickUpCrateState", 32, 32 },
{ "SageAIGuardRetaliateAttackAggressorState", 32, 32 },
{ "SageAITNGuardMachinePool", 32, 32 },
{ "SageAITNGuardInnerState", 32, 32 },
{ "SageAITNGuardIdleState", 32, 32 },
{ "SageAITNGuardOuterState", 32, 32 },
{ "SageAITNGuardReturnState", 32, 32 },
{ "SageAITNGuardPickUpCrateState", 32, 32 },
{ "SageAITNGuardAttackAggressorState", 32, 32 },
{ "SageAttackStateMachine", 512, 32 },
{ "SageAIAttackApproachTargetState", 96, 32 },
{ "SageAIAttackPursueTargetState", 96, 32 },
{ "SageAIAttackAimAtTargetState", 96, 32 },
{ "SageAIAttackState", 4096, 32 },
{ "SageAIAttackSquadState", 600, 32 },
{ "SageAIDockState", 600, 32 },
{ "SageAIExitInstantlyState", 600, 32 },
{ "SageAIGuardState", 600, 32 },
{ "SageAIGuardRetaliateState", 600, 32 },
{ "SageAITunnelNetworkGuardState", 600, 32 },
{ "SageAIHuntState", 600, 32 },
{ "SageAIAttackAreaState", 600, 32 },
{ "SageAIRappelState", 600, 32 },
{ "SageAIAttackThenIdleStateMachine", 512, 32 },
{ "RA3InactiveBody", 256, 32 },
{ "RA3SupplyCenterCreate", 16, 16 },
{ "CC3SupplyCenterCreate", 32, 32 },
{ "RA3FaceAngleState", 64, 32 },
{ "RA3MinefieldBehavior", 32, 32 },
{ "CC3MinefieldBehavior", 64, 64 },
{ "RA3HordeTransportContain", 32, 16 },
{ "RA3HordeGarrisonContain", 32, 16 },
{ "RA3TunnelContain", 16, 16 },
{ "RA3CollectState", 64, 32 },
{ "RA3AbilityApproachState", 64, 32 },
{ "RA3AbilityStepState", 512, 128 },
{ "RA3InvisibilityUpdate", 64, 32 },
{ "CC3InvisibilityUpdate", 256, 128 },
{ "CC3StealthDetectorUpdate", 128, 64 },
{ "CC3StructureCollapseUpdate", 64, 32 },
{ "CC3GettingBuiltBehavior", 64, 32 },
{ "RA3KeepObjectDie", 32, 32 },
{ "CC3KeepObjectDie", 32, 32 },
{ "RA3InitiateRepairDie", 32, 32 },
{ "CC3InitiateRepairDie", 32, 32 },
{ "RA3GatherSlavesUpdate", 32, 32 },
{ "CC3GatherSlavesUpdate", 32, 32 },
{ "RA3CompositeStructureInfoModule", 32, 32 },
{ "CC3CompositeStructureInfoModule", 32, 32 },
{ "CC3RebuildHoleBehavior", 32, 32 },
{ "CC3ShroudCrateCollide", 32, 32 },
{ "CC3BannerCarrierUpgrade", 32, 32 },
{ "CC3FlammableUpdate", 64, 32 },
{ "CC3TiberiumThiefSpecialAbilityUpdate", 32, 32 },
{ "CC3AISpecialPowerUpdate", 256, 128 },
{ "RA3WallHubBehavior", 128, 64 },
{ "CC3WallHubBehavior", 128, 64 },
{ "RA3CombinedInfoModule", 64, 32 },
{ "CC3CombinedInfoModule", 64, 32 },
{ "RA3DamageStateList", 64, 32 },
{ "CC3DamageStateList", 64, 32 },
{ "RA3PowerUpdate", 64, 32 },
{ "CC3PowerUpdate", 64, 32 },
{ "RA3HealContain", 64, 32 },
{ "CC3HealContain", 64, 32 },
{ "RA3TunnelTeleportContain", 64, 32 },
{ "CC3TunnelTeleportContain", 64, 32 },
{ "RA3TiberiumGrowthModBehavior", 64, 32 },
{ "CC3TiberiumGrowthModBehavior", 64, 32 },
{ "RA3ClusterBombUpdate", 64, 32 },
{ "CC3ClusterBombUpdate", 64, 32 },
{ "RA3RandomModelCondition", 128, 64 },
{ "CC3RandomModelCondition", 128, 64 },
{ "RA3WanderAIUpdate", 64, 32 },
{ "CC3WanderAIUpdate", 64, 32 },
{ "RA3LocomotorSetUpgrade", 64, 32 },
{ "CC3LocomotorSetUpgrade", 64, 32 },
{ "RA3StorePurchasedUpgradeBehavior", 64, 32 },
{ "CC3StorePurchasedUpgradeBehavior", 64, 32 },
{ "RA3AreaRestrictSpecialPowerBehavior", 32, 16 },
{ "CC3AreaRestrictSpecialPowerBehavior", 32, 16 },
{ "RA3RestrictSpecialPowerBehavior", 64, 32 },
{ "CC3RestrictSpecialPowerBehavior", 64, 32 },
{ "RA3HelicopterSlowDeathBehavior", 128, 64 },
{ "CC3HelicopterSlowDeathBehavior", 128, 64 },
{ "RA3SwitchLocomotorsSpecialAbilityUpdate", 64, 32 },
{ "CC3SwitchLocomotorsSpecialAbilityUpdate", 64, 32 },
{ "RA3BeamTargetBehavior", 32, 16 },
{ "CC3BeamTargetBehavior", 32, 16 },
{ "CC3LargeGroupAudioUpdate", 512, 128 },
{ "CC3ArmorUpgrade", 256, 64 },
{ "CC3AudioLoopUpgrade", 64, 32 },
{ "CC3ToppleUpdate", 256, 64 },
{ "CC3AnimalAIUpdate", 64, 32 },
{ "CC3SpawnCrateUpdate", 16, 16 },
{ "CC3CrateCollide", 32, 16 },
{ "CC3HealCrateCollide", 32, 16 },
{ "CC3MoneyCrateCollide", 32, 16 },
{ "CC3VeterancyCrateCollide", 32, 16 },
{ "CC3UnitCrateCollide", 32, 16 },
{ "CC3SalvageCrateCollide", 32, 16 },
{ "CC3AttributeCrateCollide", 32, 16 },
{ "CC3RandomCrateCollide", 32, 16 },
{ "RA3SpotlightDraw", 64, 32 },
{ "CC3SpotlightDraw", 64, 32 },
{ "CC3StreakDraw", 128, 32 },
{ "RA3CaptureBehavior", 16, 16 },
{ "RA3FindCoverBehavior", 256, 64 },
{ "RA3ShieldBody", 16, 16 },
{ "RA3ShieldBodyUpdate", 16, 16 },
{ "RA3DistributedMoney", 64, 32 },
{ "RA3TiberiumCrystalBehavior", 4096, 512 },
{ "RA3TiberiumFieldBehavior", 32, 16 },
{ "RA3HordeMemberUpdate", 256, 64 },
{ "CC3HordeAIUpdate", 64, 32 },
{ "CC3BuildingBehavior", 64, 32 },
{ "CC3CaptureSpecialAbilityUpdate", 32, 16 },
{ "RA3StealthUpgrade", 64, 32 },
{ "RA3SpecialPowerDispatchSpecialPower", 64, 32 },
{ "RA3HordeDispatchSpecialPower", 128, 64 },
{ "RA3MoveToPositionAndEvacuateSpecialPower", 32, 16 },
{ "RA3CreateAndEnterObjectSpecialPower", 32, 16 },
{ "RA3UnpauseSpecialPowerUpgrade", 64, 32 },
{ "RA3TransportHelicopterAIUpdate", 32, 16 },
{ "RA3SupplyTruckAIUpdate", 64, 32 },
