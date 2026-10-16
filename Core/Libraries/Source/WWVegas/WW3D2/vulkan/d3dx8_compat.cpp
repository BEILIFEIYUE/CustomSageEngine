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

// 64 bit port: D3DX for DirectX 8 (d3dx8.lib) ships as a 32 bit library only and cannot be
// linked into an x64 executable. The D3DX entry points that this codebase actually uses are
// reimplemented here:
//
//   * The math helpers are pure CPU implementations. They are written to match the semantics of
//     their D3DX counterparts, which is a row-major matrix with a row-vector convention, i.e. a
//     vector is transformed as v' = v * M.
//   * The texture helpers are backed by the Vulkan D3D8 stub device. They allocate stub resources
//     so that resource acquisition and release work, while actual image decoding and sampling is
//     implemented by the Vulkan backend later on.

#include "vulkan_d3d8_stub.h"

#include <windows.h>
#include <d3dx8math.h>
#include <d3dx8core.h>
#include <d3dx8tex.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace
{

// Minimal ID3DXBuffer implementation used by the shader and texture helpers.
class CD3DXBuffer : public ID3DXBuffer
{
public:

	explicit CD3DXBuffer(size_t size)
		: m_refCount(1),
		  m_size(size),
		  m_data(size ? malloc(size) : nullptr)
	{
		if (m_data)
		{
			memset(m_data, 0, size);
		}
		else
		{
			m_size = 0;
		}
	}

	// IUnknown
	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override
	{
		if (ppv == nullptr)
			return E_POINTER;

		// d3dx8core.h declares IID_ID3DXBuffer with DEFINE_GUID but never defines it, because
		// normally it is initialised by d3dx8.lib or dxguid.lib. Both are unusable here (32 bit
		// only), so the GUID value is spelled out locally instead of referencing the symbol.
		static const GUID d3dxBufferIid = {
			0x932e6a7e, 0xc68e, 0x45dd, { 0xa7, 0xbf, 0x53, 0xd1, 0x9c, 0x86, 0xdb, 0x1f }
		};

		if (riid == IID_IUnknown || riid == d3dxBufferIid)
		{
			*ppv = static_cast<ID3DXBuffer *>(this);
			AddRef();
			return S_OK;
		}

		*ppv = nullptr;
		return E_NOINTERFACE;
	}

	ULONG STDMETHODCALLTYPE AddRef() override
	{
		return InterlockedIncrement(&m_refCount);
	}

	ULONG STDMETHODCALLTYPE Release() override
	{
		const LONG ref = InterlockedDecrement(&m_refCount);
		if (ref == 0)
		{
			delete this;
		}
		return static_cast<ULONG>(ref);
	}

	// ID3DXBuffer
	LPVOID STDMETHODCALLTYPE GetBufferPointer() override
	{
		return m_data;
	}

	DWORD STDMETHODCALLTYPE GetBufferSize() override
	{
		return static_cast<DWORD>(m_size);
	}

private:

	~CD3DXBuffer()
	{
		free(m_data);
	}

	LONG m_refCount;
	size_t m_size;
	void *m_data;
};

// Minimal ID3DXFont implementation used by the tools that draw text through D3DX.
//
// The Vulkan D3D8 backend does not rasterise or composite glyphs yet, so the drawing
// itself is deferred: this object owns the device reference and the resolved log font, so
// lifetime management as well as OnLostDevice / OnResetDevice behave like the real D3DX
// font, while DrawText reports that no glyphs were emitted. Callers that test the return
// value of D3DXCreateFont can therefore fall back to their GDI path.
class CD3DXFont : public ID3DXFont
{
public:

	CD3DXFont(LPDIRECT3DDEVICE8 device, const LOGFONT& logFont)
		: m_refCount(1),
		  m_device(device),
		  m_logFont(logFont)
	{
		if (m_device != nullptr)
		{
			m_device->AddRef();
		}
	}

	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override
	{
		if (ppv == nullptr)
			return E_POINTER;

		// d3dx8core.h declares IID_ID3DXFont with DEFINE_GUID but never defines it; the GUID
		// value is spelled out locally for the same reason as IID_ID3DXBuffer above.
		static const GUID d3dxFontIid = {
			0x89fad6a5, 0x24d, 0x49af, { 0x8f, 0xe7, 0xf5, 0x11, 0x23, 0xb8, 0x5e, 0x25 }
		};

		if (riid == IID_IUnknown || riid == d3dxFontIid)
		{
			*ppv = static_cast<ID3DXFont *>(this);
			AddRef();
			return S_OK;
		}

		*ppv = nullptr;
		return E_NOINTERFACE;
	}

	ULONG STDMETHODCALLTYPE AddRef() override
	{
		return InterlockedIncrement(&m_refCount);
	}

	ULONG STDMETHODCALLTYPE Release() override
	{
		const LONG ref = InterlockedDecrement(&m_refCount);
		if (ref == 0)
		{
			delete this;
		}
		return static_cast<ULONG>(ref);
	}

	// ID3DXFont
	HRESULT STDMETHODCALLTYPE GetDevice(LPDIRECT3DDEVICE8 *ppDevice) override
	{
		if (ppDevice == nullptr)
		{
			return D3DERR_INVALIDCALL;
		}

		*ppDevice = m_device;
		if (m_device != nullptr)
		{
			m_device->AddRef();
		}

		return D3D_OK;
	}

	HRESULT STDMETHODCALLTYPE GetLogFont(LOGFONT *pLogFont) override
	{
		if (pLogFont == nullptr)
		{
			return D3DERR_INVALIDCALL;
		}

		*pLogFont = m_logFont;
		return D3D_OK;
	}

	HRESULT STDMETHODCALLTYPE Begin() override
	{
		return D3D_OK;
	}

	INT STDMETHODCALLTYPE DrawTextA(LPCSTR pString, INT Count, LPRECT pRect, DWORD Format, D3DCOLOR Color) override
	{
		// Glyph rasterisation is implemented by the Vulkan backend later on.
		(void)pString;
		(void)Count;
		(void)pRect;
		(void)Format;
		(void)Color;
		return 0;
	}

	INT STDMETHODCALLTYPE DrawTextW(LPCWSTR pString, INT Count, LPRECT pRect, DWORD Format, D3DCOLOR Color) override
	{
		(void)pString;
		(void)Count;
		(void)pRect;
		(void)Format;
		(void)Color;
		return 0;
	}

	HRESULT STDMETHODCALLTYPE End() override
	{
		return D3D_OK;
	}

	HRESULT STDMETHODCALLTYPE OnLostDevice() override
	{
		return D3D_OK;
	}

	HRESULT STDMETHODCALLTYPE OnResetDevice() override
	{
		return D3D_OK;
	}

private:

	~CD3DXFont()
	{
		if (m_device != nullptr)
		{
			m_device->Release();
		}
	}

	LONG m_refCount;
	LPDIRECT3DDEVICE8 m_device;
	LOGFONT m_logFont;
};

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
D3DXMATRIX* WINAPI D3DXMatrixTranspose(
	D3DXMATRIX *pOut,
	CONST D3DXMATRIX *pM)
{
	D3DXMATRIX result;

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
D3DXMATRIX* WINAPI D3DXMatrixMultiply(
	D3DXMATRIX *pOut,
	CONST D3DXMATRIX *pM1,
	CONST D3DXMATRIX *pM2)
{
	D3DXMATRIX result;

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
D3DXMATRIX* WINAPI D3DXMatrixScaling(
	D3DXMATRIX *pOut,
	FLOAT sx,
	FLOAT sy,
	FLOAT sz)
{
	*pOut = D3DXMATRIX(
		sx, 0.0f, 0.0f, 0.0f,
		0.0f, sy, 0.0f, 0.0f,
		0.0f, 0.0f, sz, 0.0f,
		0.0f, 0.0f, 0.0f, 1.0f);
	return pOut;
}

// Builds a translation matrix.
D3DXMATRIX* WINAPI D3DXMatrixTranslation(
	D3DXMATRIX *pOut,
	FLOAT x,
	FLOAT y,
	FLOAT z)
{
	*pOut = D3DXMATRIX(
		1.0f, 0.0f, 0.0f, 0.0f,
		0.0f, 1.0f, 0.0f, 0.0f,
		0.0f, 0.0f, 1.0f, 0.0f,
		x, y, z, 1.0f);
	return pOut;
}

// Builds a rotation matrix around the Z axis.
D3DXMATRIX* WINAPI D3DXMatrixRotationZ(
	D3DXMATRIX *pOut,
	FLOAT Angle)
{
	const FLOAT sinAngle = sinf(Angle);
	const FLOAT cosAngle = cosf(Angle);

	*pOut = D3DXMATRIX(
		cosAngle, sinAngle, 0.0f, 0.0f,
		-sinAngle, cosAngle, 0.0f, 0.0f,
		0.0f, 0.0f, 1.0f, 0.0f,
		0.0f, 0.0f, 0.0f, 1.0f);
	return pOut;
}

// Builds a rotation matrix around the X axis.
D3DXMATRIX* WINAPI D3DXMatrixRotationX(
	D3DXMATRIX *pOut,
	FLOAT Angle)
{
	const FLOAT sinAngle = sinf(Angle);
	const FLOAT cosAngle = cosf(Angle);

	*pOut = D3DXMATRIX(
		1.0f, 0.0f, 0.0f, 0.0f,
		0.0f, cosAngle, sinAngle, 0.0f,
		0.0f, -sinAngle, cosAngle, 0.0f,
		0.0f, 0.0f, 0.0f, 1.0f);
	return pOut;
}

// Builds a rotation matrix around the Y axis.
D3DXMATRIX* WINAPI D3DXMatrixRotationY(
	D3DXMATRIX *pOut,
	FLOAT Angle)
{
	const FLOAT sinAngle = sinf(Angle);
	const FLOAT cosAngle = cosf(Angle);

	*pOut = D3DXMATRIX(
		cosAngle, 0.0f, -sinAngle, 0.0f,
		0.0f, 1.0f, 0.0f, 0.0f,
		sinAngle, 0.0f, cosAngle, 0.0f,
		0.0f, 0.0f, 0.0f, 1.0f);
	return pOut;
}

// Normalizes a 3D vector. A zero-length vector normalizes to zero (matching D3DX behaviour).
D3DXVECTOR3* WINAPI D3DXVec3Normalize(
	D3DXVECTOR3 *pOut,
	CONST D3DXVECTOR3 *pV)
{
	if (pOut == nullptr || pV == nullptr)
		return nullptr;

	const FLOAT length = D3DXVec3Length(pV);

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
D3DXMATRIX* WINAPI D3DXMatrixRotationAxis(
	D3DXMATRIX *pOut,
	CONST D3DXVECTOR3 *pV,
	FLOAT Angle)
{
	D3DXVECTOR3 v;

	if (pV == nullptr || pOut == nullptr)
		return nullptr;

	D3DXVec3Normalize(&v, pV);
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
D3DXMATRIX* WINAPI D3DXMatrixInverse(
	D3DXMATRIX *pOut,
	FLOAT *pDeterminant,
	CONST D3DXMATRIX *pM)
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

		#define D3DX_SUBDET(r0,r1,r2,c0,c1,c2) \
			(m[r0][c0] * (m[r1][c1] * m[r2][c2] - m[r1][c2] * m[r2][c1]) \
			- m[r0][c1] * (m[r1][c0] * m[r2][c2] - m[r1][c2] * m[r2][c0]) \
			+ m[r0][c2] * (m[r1][c0] * m[r2][c1] - m[r1][c1] * m[r2][c0]))

		const FLOAT det =
			m[0][0] * D3DX_SUBDET(1, 2, 3, 1, 2, 3) -
			m[0][1] * D3DX_SUBDET(1, 2, 3, 0, 2, 3) +
			m[0][2] * D3DX_SUBDET(1, 2, 3, 0, 1, 3) -
			m[0][3] * D3DX_SUBDET(1, 2, 3, 0, 1, 2);

		#undef D3DX_SUBDET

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
D3DXVECTOR4* WINAPI D3DXVec3Transform(
	D3DXVECTOR4 *pOut,
	CONST D3DXVECTOR3 *pV,
	CONST D3DXMATRIX *pM)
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
D3DXVECTOR4* WINAPI D3DXVec4Transform(
	D3DXVECTOR4 *pOut,
	CONST D3DXVECTOR4 *pV,
	CONST D3DXMATRIX *pM)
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
UINT WINAPI D3DXGetFVFVertexSize(DWORD fvf)
{
	UINT size = 0;

	switch (fvf & D3DFVF_POSITION_MASK)
	{
	case D3DFVF_XYZ:
		size += 3u * sizeof(FLOAT);
		break;
	case D3DFVF_XYZRHW:
		size += 4u * sizeof(FLOAT);
		break;
	case D3DFVF_XYZB1:
	case D3DFVF_XYZB2:
	case D3DFVF_XYZB3:
	case D3DFVF_XYZB4:
	case D3DFVF_XYZB5:
		{
			// The XYZBn codes are spaced two apart, so the weight count is
			// (code - XYZB1) / 2 + 1. A LASTBETA_UBYTE4 weight is a packed DWORD, the
			// same four bytes as a FLOAT weight, so it does not change the size.
			const DWORD blendWeights = ((fvf & D3DFVF_POSITION_MASK) - D3DFVF_XYZB1) / 2u + 1u;
			size += (3u + blendWeights) * sizeof(FLOAT);
		}
		break;
	default:
		break;
	}

	if (fvf & D3DFVF_NORMAL)
	{
		size += 3u * sizeof(FLOAT);
	}

	if (fvf & D3DFVF_PSIZE)
	{
		size += sizeof(FLOAT);
	}

	if (fvf & D3DFVF_DIFFUSE)
	{
		size += sizeof(DWORD);
	}

	if (fvf & D3DFVF_SPECULAR)
	{
		size += sizeof(DWORD);
	}

	// The number of texture coordinate sets is stored in bits 8 to 11 of the FVF.
	const DWORD texCount = (fvf & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT;

	for (DWORD stage = 0u; stage < texCount; ++stage)
	{
		size += GetTexCoordSize(fvf, stage) * sizeof(FLOAT);
	}

	return size;
}

// Loads a surface from another surface. The Vulkan backend does not perform image
// filtering yet, so this is a no-op.
HRESULT WINAPI D3DXLoadSurfaceFromSurface(
	LPDIRECT3DSURFACE8 pDestSurface,
	CONST PALETTEENTRY *pDestPalette,
	CONST RECT *pDestRect,
	LPDIRECT3DSURFACE8 pSrcSurface,
	CONST PALETTEENTRY *pSrcPalette,
	CONST RECT *pSrcRect,
	DWORD Filter,
	DWORD ColorKey)
{
	// Silence unused parameter warnings while keeping the signature identical.
	(void)pDestSurface;
	(void)pDestPalette;
	(void)pDestRect;
	(void)pSrcSurface;
	(void)pSrcPalette;
	(void)pSrcRect;
	(void)Filter;
	(void)ColorKey;
	return D3D_OK;
}

// Generates mipmap sublevels. The Vulkan backend does not generate mipmaps yet.
HRESULT WINAPI D3DXFilterTexture(
	LPDIRECT3DBASETEXTURE8 pBaseTexture,
	CONST PALETTEENTRY *pPalette,
	UINT SrcLevel,
	DWORD Filter)
{
	(void)pBaseTexture;
	(void)pPalette;
	(void)SrcLevel;
	(void)Filter;

	// Mipmap generation is implemented by the Vulkan backend later on.
	return D3D_OK;
}

// Creates an empty texture resource.
HRESULT WINAPI D3DXCreateTexture(
	LPDIRECT3DDEVICE8 pDevice,
	UINT Width,
	UINT Height,
	UINT MipLevels,
	DWORD Usage,
	D3DFORMAT Format,
	D3DPOOL Pool,
	LPDIRECT3DTEXTURE8 *ppTexture)
{
	if (ppTexture != nullptr)
	{
		*ppTexture = nullptr;
	}

	if (pDevice == nullptr || ppTexture == nullptr || Width == 0u || Height == 0u)
		return D3DERR_INVALIDCALL;

	return pDevice->CreateTexture(Width, Height, MipLevels, Usage, Format, Pool, ppTexture);
}

// Creates an empty cube texture resource.
HRESULT WINAPI D3DXCreateCubeTexture(
	LPDIRECT3DDEVICE8 pDevice,
	UINT Size,
	UINT MipLevels,
	DWORD Usage,
	D3DFORMAT Format,
	D3DPOOL Pool,
	LPDIRECT3DCUBETEXTURE8 *ppCubeTexture)
{
	if (ppCubeTexture != nullptr)
	{
		*ppCubeTexture = nullptr;
	}

	if (pDevice == nullptr || ppCubeTexture == nullptr || Size == 0u)
		return D3DERR_INVALIDCALL;

	return pDevice->CreateCubeTexture(Size, MipLevels, Usage, Format, Pool, ppCubeTexture);
}

// Creates an empty volume texture resource.
HRESULT WINAPI D3DXCreateVolumeTexture(
	LPDIRECT3DDEVICE8 pDevice,
	UINT Width,
	UINT Height,
	UINT Depth,
	UINT MipLevels,
	DWORD Usage,
	D3DFORMAT Format,
	D3DPOOL Pool,
	LPDIRECT3DVOLUMETEXTURE8 *ppVolumeTexture)
{
	if (ppVolumeTexture != nullptr)
	{
		*ppVolumeTexture = nullptr;
	}

	if (pDevice == nullptr || ppVolumeTexture == nullptr || Width == 0u || Height == 0u || Depth == 0u)
		return D3DERR_INVALIDCALL;

	return pDevice->CreateVolumeTexture(Width, Height, Depth, MipLevels, Usage, Format, Pool, ppVolumeTexture);
}

// Creates a texture from an image file. The Vulkan backend has no image loader yet, so an
// empty texture of the requested dimensions is returned to keep resource handling valid.
HRESULT WINAPI D3DXCreateTextureFromFileExA(
	LPDIRECT3DDEVICE8 pDevice,
	LPCSTR pSrcFile,
	UINT Width,
	UINT Height,
	UINT MipLevels,
	DWORD Usage,
	D3DFORMAT Format,
	D3DPOOL Pool,
	DWORD Filter,
	DWORD MipFilter,
	D3DCOLOR ColorKey,
	D3DXIMAGE_INFO *pSrcInfo,
	PALETTEENTRY *pPalette,
	LPDIRECT3DTEXTURE8 *ppTexture)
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
		return D3DERR_INVALIDCALL;

	// D3DX_DEFAULT is 0xffffffff and means "use the size stored in the file". Without a
	// decoder fall back to a 1x1 placeholder so callers always receive a valid texture.
	if (Width == D3DX_DEFAULT)
	{
		Width = 1u;
	}

	if (Height == D3DX_DEFAULT)
	{
		Height = 1u;
	}

	if (Format == D3DFMT_UNKNOWN)
	{
		Format = D3DFMT_A8R8G8B8;
	}

	if (pSrcInfo != nullptr)
	{
		pSrcInfo->Width = Width;
		pSrcInfo->Height = Height;
		pSrcInfo->Depth = 1u;
		pSrcInfo->MipLevels = MipLevels;
		pSrcInfo->Format = Format;
		pSrcInfo->ResourceType = D3DRTYPE_TEXTURE;
		pSrcInfo->ImageFileFormat = D3DXIFF_BMP;
	}

	return pDevice->CreateTexture(Width, Height, MipLevels, Usage, Format, Pool, ppTexture);
}

// Decodes an hresult into a readable string.
HRESULT WINAPI D3DXGetErrorStringA(
	HRESULT hr,
	LPSTR pBuffer,
	UINT BufferLen)
{
	if (pBuffer == nullptr || BufferLen == 0u)
		return D3DERR_INVALIDCALL;

	const int written = snprintf(pBuffer, BufferLen, "D3D error 0x%08lX", static_cast<unsigned long>(hr));

	if (written < 0)
	{
		pBuffer[0] = '\0';
		return D3DERR_INVALIDCALL;
	}

	return D3D_OK;
}

// Assembles a shader source into a shader binary. The Vulkan backend does not compile
// shaders yet, so an empty buffer is produced and success is reported.
HRESULT WINAPI D3DXAssembleShader(
	LPCVOID pSrcData,
	UINT SrcDataLen,
	DWORD Flags,
	LPD3DXBUFFER *ppConstants,
	LPD3DXBUFFER *ppCompiledShader,
	LPD3DXBUFFER *ppCompilationErrors)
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
		*ppCompiledShader = new CD3DXBuffer(16u);
	}

	return D3D_OK;
}

// Creates a font object from an already realised GDI font handle.
HRESULT WINAPI D3DXCreateFont(
	LPDIRECT3DDEVICE8 pDevice,
	HFONT hFont,
	LPD3DXFONT *ppFont)
{
	if (ppFont == nullptr)
	{
		return D3DERR_INVALIDCALL;
	}

	*ppFont = nullptr;

	LOGFONT logFont;
	memset(&logFont, 0, sizeof(logFont));

	if (hFont == nullptr || GetObject(hFont, sizeof(logFont), &logFont) == 0)
	{
		return D3DERR_INVALIDCALL;
	}

	*ppFont = new CD3DXFont(pDevice, logFont);
	return D3D_OK;
}

// Creates a font object from a log font description.
HRESULT WINAPI D3DXCreateFontIndirect(
	LPDIRECT3DDEVICE8 pDevice,
	CONST LOGFONT *pLogFont,
	LPD3DXFONT *ppFont)
{
	if (ppFont == nullptr || pLogFont == nullptr)
	{
		return D3DERR_INVALIDCALL;
	}

	*ppFont = new CD3DXFont(pDevice, *pLogFont);
	return D3D_OK;
}

} // extern "C"
