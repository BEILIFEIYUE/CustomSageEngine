// RA3PrematureDischargeSpecialPowerOld.inl: the discharge first, then the power (GGC_RA3_DISCHARGE_POWER_OLD=1). Part of RA3PrematureDischargeSpecialPower.cpp

//-------------------------------------------------------------------------------------------------
void RA3PrematureDischargeSpecialPower::doSpecialPowerOld( UnsignedInt commandOptions )
{
	if (ra3GateBlocks() || !isReady() || !ra3CanAfford() || !ra3ConditionsAllow(nullptr))
		return;
	executeDischarge();
	RA3SpecialPowerModule::doSpecialPower(commandOptions);
}

//-------------------------------------------------------------------------------------------------
void RA3PrematureDischargeSpecialPower::doSpecialPowerAtObjectOld( Object *obj, UnsignedInt commandOptions )
{
	if (ra3GateBlocks() || !isReady() || !ra3CanAfford() || !ra3ConditionsAllow(obj))
		return;
	executeDischarge();
	RA3SpecialPowerModule::doSpecialPowerAtObject(obj, commandOptions);
}

//-------------------------------------------------------------------------------------------------
void RA3PrematureDischargeSpecialPower::doSpecialPowerAtLocationOld( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	if (ra3GateBlocks() || !isReady() || !ra3CanAfford() || !ra3ConditionsAllow(nullptr))
		return;
	executeDischarge();
	RA3SpecialPowerModule::doSpecialPowerAtLocation(loc, angle, commandOptions);
}
