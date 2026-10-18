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
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// gfxx.cpp -- see gfxx.h.
//
//   * The math helpers are pure CPU implementations of the D3DX 8 conventions: a row-major
//     matrix with a row-vector convention, i.e. a vector is transformed as v' = v * M.
//     BezierSegment (game logic) uses them, so their results must not change.
//   * The texture helpers create resources on the device (gfx.h).

#include "gfxx.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// --- GfxBuffer / GfxFont ---------------------------------------------------------------
GfxBuffer::GfxBuffer(size_t size)
	: size_(size),
	  data_(size ? calloc(1, size) : nullptr)
{
	if (!data_)
		size_ = 0;
}

GfxBuffer::~GfxBuffer()
{
	free(data_);
}

ULONG GfxBuffer::Release()
{
	if (refs_ <= 0) return 0;
	if (--refs_ == 0) { delete this; return 0; }
	return (ULONG)refs_;
}

GfxFont::GfxFont(GfxDevice* device, const LOGFONT& logFont)
	: device_(device),
	  logFont_(logFont)
{
	if (device_)
		device_->AddRef();
}

GfxFont::~GfxFont()
{
	if (device_)
		device_->Release();
}

ULONG GfxFont::Release()
{
	if (refs_ <= 0) return 0;
	if (--refs_ == 0) { delete this; return 0; }
	return (ULONG)refs_;
}

HRESULT GfxFont::GetDevice(GfxDevice** device)
{
	if (!device)
		return GFXERR_INVALIDCALL;
	*device = device_;
	if (device_)
		device_->AddRef();
	return GFX_OK;
}

namespace
{

// Returns the number of float components of the texture coordinate set of the given stage.
//
// Each stage stores a two bit texture format code in bits (2 * stage + 16) and (2 * stage + 17),
// which maps to the component count as 0 -> 2, 1 -> 3, 2 -> 4, 3 -> 1.
UINT GetTexCoordSize(DWORD fvf, DWORD stage)
{
	static const UINT componentCounts[4] = { 2u, 3u, 4u, 1u };

	const DWORD formatCode = (fvf >> (2u * stage + 16u)) & 0x3u;

	return componentCounts[formatCode];
}

} // namespace


extern "C"
{

// Matrix transpose.
GfxMatrix4* WINAPI GfxMatrixTranspose(
	GfxMatrix4 *pOut,
	CONST GfxMatrix4 *pM)
{
	GfxMatrix4 result;

	for (int row = 0; row < 4; ++row)
	{
		for (int col = 0; col < 4; ++col)
		{
			result.m[row][col] = pM->m[col][row];
		}
	}

	*pOut = result;
	return pOut;
}

// Out = M1 * M2, using the row-major row-vector convention of D3DX.
GfxMatrix4* WINAPI GfxMatrixMultiply(
	GfxMatrix4 *pOut,
	CONST GfxMatrix4 *pM1,
	CONST GfxMatrix4 *pM2)
{
	GfxMatrix4 result;

	for (int row = 0; row < 4; ++row)
	{
		for (int col = 0; col < 4; ++col)
		{
			FLOAT sum = 0.0f;
			for (int k = 0; k < 4; ++k)
			{
				sum += pM1->m[row][k] * pM2->m[k][col];
			}
			result.m[row][col] = sum;
		}
	}

	*pOut = result;
	return pOut;
}

// Builds a scale matrix.
GfxMatrix4* WINAPI GfxMatrixScaling(
	GfxMatrix4 *pOut,
	FLOAT sx,
	FLOAT sy,
	FLOAT sz)
{
	*pOut = GfxMatrix4(
		sx, 0.0f, 0.0f, 0.0f,
		0.0f, sy, 0.0f, 0.0f,
		0.0f, 0.0f, sz, 0.0f,
		0.0f, 0.0f, 0.0f, 1.0f);
	return pOut;
}

// Builds a translation matrix.
GfxMatrix4* WINAPI GfxMatrixTranslation(
	GfxMatrix4 *pOut,
	FLOAT x,
	FLOAT y,
	FLOAT z)
{
	*pOut = GfxMatrix4(
		1.0f, 0.0f, 0.0f, 0.0f,
		0.0f, 1.0f, 0.0f, 0.0f,
		0.0f, 0.0f, 1.0f, 0.0f,
		x, y, z, 1.0f);
	return pOut;
}

// Builds a rotation matrix around the Z axis.
GfxMatrix4* WINAPI GfxMatrixRotationZ(
	GfxMatrix4 *pOut,
	FLOAT Angle)
{
	const FLOAT sinAngle = sinf(Angle);
	const FLOAT cosAngle = cosf(Angle);

	*pOut = GfxMatrix4(
		cosAngle, sinAngle, 0.0f, 0.0f,
		-sinAngle, cosAngle, 0.0f, 0.0f,
		0.0f, 0.0f, 1.0f, 0.0f,
		0.0f, 0.0f, 0.0f, 1.0f);
	return pOut;
}

// Builds a rotation matrix around the X axis.
GfxMatrix4* WINAPI GfxMatrixRotationX(
	GfxMatrix4 *pOut,
	FLOAT Angle)
{
	const FLOAT sinAngle = sinf(Angle);
	const FLOAT cosAngle = cosf(Angle);

	*pOut = GfxMatrix4(
		1.0f, 0.0f, 0.0f, 0.0f,
		0.0f, cosAngle, sinAngle, 0.0f,
		0.0f, -sinAngle, cosAngle, 0.0f,
		0.0f, 0.0f, 0.0f, 1.0f);
	return pOut;
}

// Builds a rotation matrix around the Y axis.
GfxMatrix4* WINAPI GfxMatrixRotationY(
	GfxMatrix4 *pOut,
	FLOAT Angle)
{
	const FLOAT sinAngle = sinf(Angle);
	const FLOAT cosAngle = cosf(Angle);

	*pOut = GfxMatrix4(
		cosAngle, 0.0f, -sinAngle, 0.0f,
		0.0f, 1.0f, 0.0f, 0.0f,
		sinAngle, 0.0f, cosAngle, 0.0f,
		0.0f, 0.0f, 0.0f, 1.0f);
	return pOut;
}

// Normalizes a 3D vector. A zero-length vector normalizes to zero (matching D3DX behaviour).
GfxVector3* WINAPI GfxVec3Normalize(
	GfxVector3 *pOut,
	CONST GfxVector3 *pV)
{
	if (pOut == nullptr || pV == nullptr)
		return nullptr;

	const FLOAT length = GfxVec3Length(pV);

	if (length <= 0.0f)
	{
		pOut->x = 0.0f;
		pOut->y = 0.0f;
		pOut->z = 0.0f;
		return pOut;
	}

	const FLOAT inverseLength = 1.0f / length;
	pOut->x = pV->x * inverseLength;
	pOut->y = pV->y * inverseLength;
	pOut->z = pV->z * inverseLength;
	return pOut;
}

// Builds a rotation matrix around an arbitrary axis.
GfxMatrix4* WINAPI GfxMatrixRotationAxis(
	GfxMatrix4 *pOut,
	CONST GfxVector3 *pV,
	FLOAT Angle)
{
	GfxVector3 v;

	if (pV == nullptr || pOut == nullptr)
		return nullptr;

	GfxVec3Normalize(&v, pV);
	const FLOAT sinAngle = sinf(Angle);
	const FLOAT cosAngle = cosf(Angle);
	const FLOAT oneMinusCos = 1.0f - cosAngle;

	pOut->m[0][0] = oneMinusCos * v.x * v.x + cosAngle;
	pOut->m[1][0] = oneMinusCos * v.x * v.y - sinAngle * v.z;
	pOut->m[2][0] = oneMinusCos * v.x * v.z + sinAngle * v.y;
	pOut->m[3][0] = 0.0f;

	pOut->m[0][1] = oneMinusCos * v.y * v.x + sinAngle * v.z;
	pOut->m[1][1] = oneMinusCos * v.y * v.y + cosAngle;
	pOut->m[2][1] = oneMinusCos * v.y * v.z - sinAngle * v.x;
	pOut->m[3][1] = 0.0f;

	pOut->m[0][2] = oneMinusCos * v.z * v.x - sinAngle * v.y;
	pOut->m[1][2] = oneMinusCos * v.z * v.y + sinAngle * v.x;
	pOut->m[2][2] = oneMinusCos * v.z * v.z + cosAngle;
	pOut->m[3][2] = 0.0f;

	pOut->m[0][3] = 0.0f;
	pOut->m[1][3] = 0.0f;
	pOut->m[2][3] = 0.0f;
	pOut->m[3][3] = 1.0f;

	return pOut;
}

// Full 4x4 matrix inversion via Gauss-Jordan elimination with full (row and column)
// pivoting. Returns nullptr when the matrix is singular, which matches the D3DX contract.
GfxMatrix4* WINAPI GfxMatrixInverse(
	GfxMatrix4 *pOut,
	FLOAT *pDeterminant,
	CONST GfxMatrix4 *pM)
{
	FLOAT a[4][8];
	int pivotCols[4];

	for (int row = 0; row < 4; ++row)
	{
		for (int col = 0; col < 4; ++col)
		{
			a[row][col] = pM->m[row][col];
			a[row][col + 4] = (row == col) ? 1.0f : 0.0f;
		}
	}

	for (int step = 0; step < 4; ++step)
	{
		// Find the pivot with the largest absolute value in the remaining rows / columns.
		int pivotRow = step;
		int pivotCol = step;
		FLOAT best = 0.0f;

		for (int row = step; row < 4; ++row)
		{
			for (int col = step; col < 4; ++col)
			{
				const FLOAT value = (a[row][col] < 0.0f) ? -a[row][col] : a[row][col];
				if (value > best)
				{
					best = value;
					pivotRow = row;
					pivotCol = col;
				}
			}
		}

		if (best == 0.0f)
		{
			// Singular matrix, no inverse exists.
			if (pDeterminant)
			{
				*pDeterminant = 0.0f;
			}
			return nullptr;
		}

		if (pivotRow != step)
		{
			for (int col = 0; col < 8; ++col)
			{
				const FLOAT tmp = a[step][col];
				a[step][col] = a[pivotRow][col];
				a[pivotRow][col] = tmp;
			}
		}

		if (pivotCol != step)
		{
			for (int row = 0; row < 4; ++row)
			{
				const FLOAT tmp = a[row][step];
				a[row][step] = a[row][pivotCol];
				a[row][pivotCol] = tmp;
			}
		}

		pivotCols[step] = pivotCol;

		const FLOAT pivot = a[step][step];
		for (int col = 0; col < 8; ++col)
		{
			a[step][col] /= pivot;
		}
		a[step][step] = 1.0f;

		for (int row = 0; row < 4; ++row)
		{
			if (row == step)
			{
				continue;
			}

			const FLOAT factor = a[row][step];
			for (int col = 0; col < 8; ++col)
			{
				a[row][col] -= factor * a[step][col];
			}
			a[row][step] = 0.0f;
		}
	}

	// Full pivoting also permuted the columns of the left half, so the right half holds
	// P^-1 * A^-1 rather than A^-1. Replaying the recorded column transpositions on the
	// rows of the right half in reverse order (each transposition is its own inverse)
	// yields A^-1.
	for (int step = 3; step >= 0; --step)
	{
		if (pivotCols[step] != step)
		{
			for (int col = 0; col < 4; ++col)
			{
				const FLOAT tmp = a[step][col + 4];
				a[step][col + 4] = a[pivotCols[step]][col + 4];
				a[pivotCols[step]][col + 4] = tmp;
			}
		}
	}

	if (pDeterminant)
	{
		// The determinant is not tracked by the elimination above. Recover it from the
		// original matrix with cofactor expansion, which is sufficient for the 4x4 case.
		const FLOAT(&m)[4][4] = pM->m;

		#define GFX_SUBDET(r0,r1,r2,c0,c1,c2) \
			(m[r0][c0] * (m[r1][c1] * m[r2][c2] - m[r1][c2] * m[r2][c1]) \
			- m[r0][c1] * (m[r1][c0] * m[r2][c2] - m[r1][c2] * m[r2][c0]) \
			+ m[r0][c2] * (m[r1][c0] * m[r2][c1] - m[r1][c1] * m[r2][c0]))

		const FLOAT det =
			m[0][0] * GFX_SUBDET(1, 2, 3, 1, 2, 3) -
			m[0][1] * GFX_SUBDET(1, 2, 3, 0, 2, 3) +
			m[0][2] * GFX_SUBDET(1, 2, 3, 0, 1, 3) -
			m[0][3] * GFX_SUBDET(1, 2, 3, 0, 1, 2);

		#undef GFX_SUBDET

		*pDeterminant = det;
	}

	for (int row = 0; row < 4; ++row)
	{
		for (int col = 0; col < 4; ++col)
		{
			pOut->m[row][col] = a[row][col + 4];
		}
	}

	return pOut;
}

// Transform (x, y, z, 1) by matrix.
GfxVector4* WINAPI GfxVec3Transform(
	GfxVector4 *pOut,
	CONST GfxVector3 *pV,
	CONST GfxMatrix4 *pM)
{
	const FLOAT x = pV->x;
	const FLOAT y = pV->y;
	const FLOAT z = pV->z;

	pOut->x = x * pM->_11 + y * pM->_21 + z * pM->_31 + pM->_41;
	pOut->y = x * pM->_12 + y * pM->_22 + z * pM->_32 + pM->_42;
	pOut->z = x * pM->_13 + y * pM->_23 + z * pM->_33 + pM->_43;
	pOut->w = x * pM->_14 + y * pM->_24 + z * pM->_34 + pM->_44;

	return pOut;
}

// Transform a 4 component vector by matrix.
GfxVector4* WINAPI GfxVec4Transform(
	GfxVector4 *pOut,
	CONST GfxVector4 *pV,
	CONST GfxMatrix4 *pM)
{
	const FLOAT x = pV->x;
	const FLOAT y = pV->y;
	const FLOAT z = pV->z;
	const FLOAT w = pV->w;

	pOut->x = x * pM->_11 + y * pM->_21 + z * pM->_31 + w * pM->_41;
	pOut->y = x * pM->_12 + y * pM->_22 + z * pM->_32 + w * pM->_42;
	pOut->z = x * pM->_13 + y * pM->_23 + z * pM->_33 + w * pM->_43;
	pOut->w = x * pM->_14 + y * pM->_24 + z * pM->_34 + w * pM->_44;

	return pOut;
}

// Returns the size in bytes of a single vertex described by the given FVF.
UINT WINAPI GfxGetFVFVertexSize(DWORD fvf)
{
	UINT size = 0;

	switch (fvf & GFXFVF_POSITION_MASK)
	{
	case GFXFVF_XYZ:
		size += 3u * sizeof(FLOAT);
		break;
	case GFXFVF_XYZRHW:
		size += 4u * sizeof(FLOAT);
		break;
	case GFXFVF_XYZB1:
	case GFXFVF_XYZB2:
	case GFXFVF_XYZB3:
	case GFXFVF_XYZB4:
	case GFXFVF_XYZB5:
		{
			// The XYZBn codes are spaced two apart, so the weight count is
			// (code - XYZB1) / 2 + 1. A LASTBETA_UBYTE4 weight is a packed DWORD, the
			// same four bytes as a FLOAT weight, so it does not change the size.
			const DWORD blendWeights = ((fvf & GFXFVF_POSITION_MASK) - GFXFVF_XYZB1) / 2u + 1u;
			size += (3u + blendWeights) * sizeof(FLOAT);
		}
		break;
	default:
		break;
	}

	if (fvf & GFXFVF_NORMAL)
	{
		size += 3u * sizeof(FLOAT);
	}

	if (fvf & GFXFVF_PSIZE)
	{
		size += sizeof(FLOAT);
	}

	if (fvf & GFXFVF_DIFFUSE)
	{
		size += sizeof(DWORD);
	}

	if (fvf & GFXFVF_SPECULAR)
	{
		size += sizeof(DWORD);
	}

	// The number of texture coordinate sets is stored in bits 8 to 11 of the FVF.
	const DWORD texCount = (fvf & GFXFVF_TEXCOUNT_MASK) >> GFXFVF_TEXCOUNT_SHIFT;

	for (DWORD stage = 0u; stage < texCount; ++stage)
	{
		size += GetTexCoordSize(fvf, stage) * sizeof(FLOAT);
	}

	return size;
}

// Loads a surface from another surface. The Vulkan backend does not perform image
// filtering yet, so this is a no-op.
HRESULT WINAPI GfxLoadSurfaceFromSurface(
	GfxSurface* pDestSurface,
	CONST PALETTEENTRY *pDestPalette,
	CONST RECT *pDestRect,
	GfxSurface* pSrcSurface,
	CONST PALETTEENTRY *pSrcPalette,
	CONST RECT *pSrcRect,
	DWORD Filter,
	DWORD ColorKey)
{
	// Palettes and colour keys are not used by the engine's calls.
	(void)pDestPalette;
	(void)pSrcPalette;
	(void)ColorKey;
	return vk8s::LoadSurfaceFromSurface(pDestSurface, pDestRect, pSrcSurface, pSrcRect, Filter);
}

// Generates mipmap sublevels. The Vulkan backend does not generate mipmaps yet.
HRESULT WINAPI GfxFilterTexture(
	GfxBaseTexture* pBaseTexture,
	CONST PALETTEENTRY *pPalette,
	UINT SrcLevel,
	DWORD Filter)
{
	(void)pPalette;
	(void)Filter;   // always a 2x2 box filter
	return vk8s::FilterTexture(pBaseTexture, SrcLevel);
}

// Creates an empty texture resource.
HRESULT WINAPI GfxCreateTexture(
	GfxDevice* pDevice,
	UINT Width,
	UINT Height,
	UINT MipLevels,
	DWORD Usage,
	GFXFORMAT Format,
	GFXPOOL Pool,
	GfxTexture* *ppTexture)
{
	if (ppTexture != nullptr)
	{
		*ppTexture = nullptr;
	}

	if (pDevice == nullptr || ppTexture == nullptr || Width == 0u || Height == 0u)
		return GFXERR_INVALIDCALL;

	return pDevice->CreateTexture(Width, Height, MipLevels, Usage, Format, Pool, ppTexture);
}

// Creates an empty cube texture resource.
HRESULT WINAPI GfxCreateCubeTexture(
	GfxDevice* pDevice,
	UINT Size,
	UINT MipLevels,
	DWORD Usage,
	GFXFORMAT Format,
	GFXPOOL Pool,
	GfxCubeTexture* *ppCubeTexture)
{
	if (ppCubeTexture != nullptr)
	{
		*ppCubeTexture = nullptr;
	}

	if (pDevice == nullptr || ppCubeTexture == nullptr || Size == 0u)
		return GFXERR_INVALIDCALL;

	return pDevice->CreateCubeTexture(Size, MipLevels, Usage, Format, Pool, ppCubeTexture);
}

// Creates an empty volume texture resource.
HRESULT WINAPI GfxCreateVolumeTexture(
	GfxDevice* pDevice,
	UINT Width,
	UINT Height,
	UINT Depth,
	UINT MipLevels,
	DWORD Usage,
	GFXFORMAT Format,
	GFXPOOL Pool,
	GfxVolumeTexture* *ppVolumeTexture)
{
	if (ppVolumeTexture != nullptr)
	{
		*ppVolumeTexture = nullptr;
	}

	if (pDevice == nullptr || ppVolumeTexture == nullptr || Width == 0u || Height == 0u || Depth == 0u)
		return GFXERR_INVALIDCALL;

	return pDevice->CreateVolumeTexture(Width, Height, Depth, MipLevels, Usage, Format, Pool, ppVolumeTexture);
}

// Creates a texture from an image file. The Vulkan backend has no image loader yet, so an
// empty texture of the requested dimensions is returned to keep resource handling valid.
HRESULT WINAPI GfxCreateTextureFromFileExA(
	GfxDevice* pDevice,
	LPCSTR pSrcFile,
	UINT Width,
	UINT Height,
	UINT MipLevels,
	DWORD Usage,
	GFXFORMAT Format,
	GFXPOOL Pool,
	DWORD Filter,
	DWORD MipFilter,
	GFXCOLOR ColorKey,
	GFXIMAGE_INFO *pSrcInfo,
	PALETTEENTRY *pPalette,
	GfxTexture* *ppTexture)
{
	(void)pSrcFile;
	(void)Filter;
	(void)MipFilter;
	(void)ColorKey;
	(void)pPalette;

	if (ppTexture != nullptr)
	{
		*ppTexture = nullptr;
	}

	if (pDevice == nullptr || ppTexture == nullptr)
		return GFXERR_INVALIDCALL;

	// GFX_DEFAULT is 0xffffffff and means "use the size stored in the file". Without a
	// decoder fall back to a 1x1 placeholder so callers always receive a valid texture.
	if (Width == GFX_DEFAULT)
	{
		Width = 1u;
	}

	if (Height == GFX_DEFAULT)
	{
		Height = 1u;
	}

	if (Format == GFXFMT_UNKNOWN)
	{
		Format = GFXFMT_A8R8G8B8;
	}

	if (pSrcInfo != nullptr)
	{
		pSrcInfo->Width = Width;
		pSrcInfo->Height = Height;
		pSrcInfo->Depth = 1u;
		pSrcInfo->MipLevels = MipLevels;
		pSrcInfo->Format = Format;
		pSrcInfo->ResourceType = GFXRTYPE_TEXTURE;
		pSrcInfo->ImageFileFormat = GFXIFF_BMP;
	}

	return pDevice->CreateTexture(Width, Height, MipLevels, Usage, Format, Pool, ppTexture);
}

// Decodes an hresult into a readable string.
HRESULT WINAPI GfxGetErrorStringA(
	HRESULT hr,
	LPSTR pBuffer,
	UINT BufferLen)
{
	if (pBuffer == nullptr || BufferLen == 0u)
		return GFXERR_INVALIDCALL;

	const int written = snprintf(pBuffer, BufferLen, "Gfx error 0x%08lX", static_cast<unsigned long>(hr));

	if (written < 0)
	{
		pBuffer[0] = '\0';
		return GFXERR_INVALIDCALL;
	}

	return GFX_OK;
}

// Assembles a shader source into a shader binary. The Vulkan backend does not compile
// shaders yet, so an empty buffer is produced and success is reported.
HRESULT WINAPI GfxAssembleShader(
	LPCVOID pSrcData,
	UINT SrcDataLen,
	DWORD Flags,
	GfxBuffer* *ppConstants,
	GfxBuffer* *ppCompiledShader,
	GfxBuffer* *ppCompilationErrors)
{
	(void)pSrcData;
	(void)SrcDataLen;
	(void)Flags;

	if (ppConstants != nullptr)
	{
		*ppConstants = nullptr;
	}

	if (ppCompilationErrors != nullptr)
	{
		*ppCompilationErrors = nullptr;
	}

	if (ppCompiledShader != nullptr)
	{
		*ppCompiledShader = new GfxBuffer(16u);
	}

	return GFX_OK;
}

// Creates a font object from an already realised GDI font handle.
HRESULT WINAPI GfxCreateFont(
	GfxDevice* pDevice,
	HFONT hFont,
	GfxFont* *ppFont)
{
	if (ppFont == nullptr)
	{
		return GFXERR_INVALIDCALL;
	}

	*ppFont = nullptr;

	LOGFONT logFont;
	memset(&logFont, 0, sizeof(logFont));

	if (hFont == nullptr || GetObject(hFont, sizeof(logFont), &logFont) == 0)
	{
		return GFXERR_INVALIDCALL;
	}

	*ppFont = new GfxFont(pDevice, logFont);
	return GFX_OK;
}

// Creates a font object from a log font description.
HRESULT WINAPI GfxCreateFontIndirect(
	GfxDevice* pDevice,
	CONST LOGFONT *pLogFont,
	GfxFont* *ppFont)
{
	if (ppFont == nullptr || pLogFont == nullptr)
	{
		return GFXERR_INVALIDCALL;
	}

	*ppFont = new GfxFont(pDevice, *pLogFont);
	return GFX_OK;
}

} // extern "C"
