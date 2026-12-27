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

// RA3PushGameOld.inl -- included by RA3PushGame.cpp

/// GGC_RA3_PATHPRIO_OLD=1: a dozer over the others, a vehicle over infantry
Int ra3OldPriorityOrder( const Object *me, const Object *other )
{
	const Bool d1 = me->isKindOf( KINDOF_DOZER ), d2 = other->isKindOf( KINDOF_DOZER );
	if (d1 != d2)
		return d1 ? 1 : -1;
	if (me->isKindOf( KINDOF_VEHICLE ) && other->isKindOf( KINDOF_INFANTRY ))
		return 1;
	if (me->isKindOf( KINDOF_INFANTRY ) && other->isKindOf( KINDOF_VEHICLE ))
		return -1;
	return 0;
}
