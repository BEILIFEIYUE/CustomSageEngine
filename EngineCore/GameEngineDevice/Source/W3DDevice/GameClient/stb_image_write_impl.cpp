/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2026 TheSuperHackers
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

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

// CustomSageEngine (V2 of the comparison with the original): the renderer's dumps named <name>.jpg are written as JPEGs here
// (vk8_core: VK8_SetDumpWriter; the renderer's library has no JPEG writer of its own)
extern "C" void VK8_SetDumpWriter(int (*writer)(const char* path, int width, int height, const unsigned char* rgb));
static int writeDumpJpeg(const char* path, int width, int height, const unsigned char* rgb)
{
	return stbi_write_jpg(path, width, height, 3, rgb, 88);
}
static const int s_dumpJpegWriter = (VK8_SetDumpWriter(&writeDumpJpeg), 0);

