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

/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : wwaudio                                                      *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/WWAudio/soundhandle.cpp                      $*
 *                                                                                             *
 *                       Author:: Patrick Smith                                                *
 *                                                                                             *
 *                     $Modtime:: 8/13/01 12:18p                                              $*
 *                                                                                             *
 *                    $Revision:: 1                                                           $*
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "soundhandle.h"
#include "Threads.h"

#include <map>
#include <mutex>
#include <utility>


//////////////////////////////////////////////////////////////////////
//
//	Per-handle user data (see soundhandle.h)
//
//////////////////////////////////////////////////////////////////////
namespace
{
	std::mutex &Handle_User_Data_Mutex ()
	{
		static std::mutex mutex;
		return mutex;
	}

	std::map<std::pair<const void *, S32>, void *> &Handle_User_Data ()
	{
		static std::map<std::pair<const void *, S32>, void *> table;
		return table;
	}
}

void
WWAudio_Set_Handle_User_Data (const void *miles_handle, S32 index, void *val)
{
	std::lock_guard<std::mutex> lock (Handle_User_Data_Mutex ());
	const std::pair<const void *, S32> key (miles_handle, index);
	if (val == nullptr) {
		Handle_User_Data ().erase (key);
	} else {
		Handle_User_Data ()[key] = val;
	}
}

void *
WWAudio_Get_Handle_User_Data (const void *miles_handle, S32 index)
{
	std::lock_guard<std::mutex> lock (Handle_User_Data_Mutex ());
	auto it = Handle_User_Data ().find (std::pair<const void *, S32> (miles_handle, index));
	return (it != Handle_User_Data ().end ()) ? it->second : nullptr;
}


//////////////////////////////////////////////////////////////////////
//
//	SoundHandleClass
//
//////////////////////////////////////////////////////////////////////
SoundHandleClass::SoundHandleClass ()	:
	Buffer (nullptr)
{
}


//////////////////////////////////////////////////////////////////////
//
//	~SoundHandleClass
//
//////////////////////////////////////////////////////////////////////
SoundHandleClass::~SoundHandleClass ()
{
	//
	//	Delay the release of the buffer (fixes a sync bug
	// with Miles internals).
	//
	if (Buffer != nullptr) {
		WWAudioThreadsClass::Add_Delayed_Release_Object (Buffer);
		Buffer = nullptr;
	}
}


//////////////////////////////////////////////////////////////////////
//
//	Initialize
//
//////////////////////////////////////////////////////////////////////
void
SoundHandleClass::Initialize (SoundBufferClass *buffer)
{
	REF_PTR_SET (Buffer, buffer);
}

