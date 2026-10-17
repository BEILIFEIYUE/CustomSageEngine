

/* this ALWAYS GENERATED file contains the IIDs and CLSIDs */

/* link this file in with the server and any clients */


 /* File created by MIDL compiler version 8.01.0628 */
/* at Mon Jan 18 22:14:07 2038
 */
/* Compiler settings for C:/personal/GeneralsGameCode/Core/Libraries/Source/EABrowserEngine\BrowserEngine.idl:
    Oicf, W1, Zp8, env=Win64 (32b run), target_arch=AMD64 8.01.0628 
    protocol : dce , ms_ext, c_ext, robust
    error checks: allocation ref bounds_check enum stub_data 
    VC __declspec() decoration level: 
         __declspec(uuid()), __declspec(selectany), __declspec(novtable)
         DECLSPEC_UUID(), MIDL_INTERFACE()
*/
/* @@MIDL_FILE_HEADING(  ) */

#pragma warning( disable: 4049 )  /* more than 64k source lines */


#ifdef __cplusplus
extern "C"{
#endif 


#include <rpc.h>
#include <rpcndr.h>

#ifdef _MIDL_USE_GUIDDEF_

#ifndef INITGUID
#define INITGUID
#include <guiddef.h>
#undef INITGUID
#else
#include <guiddef.h>
#endif

#define MIDL_DEFINE_GUID(type,name,l,w1,w2,b1,b2,b3,b4,b5,b6,b7,b8) \
        DEFINE_GUID(name,l,w1,w2,b1,b2,b3,b4,b5,b6,b7,b8)

#else // !_MIDL_USE_GUIDDEF_

#ifndef __IID_DEFINED__
#define __IID_DEFINED__

typedef struct _IID
{
    unsigned long x;
    unsigned short s1;
    unsigned short s2;
    unsigned char  c[8];
} IID;

#endif // __IID_DEFINED__

#ifndef CLSID_DEFINED
#define CLSID_DEFINED
typedef IID CLSID;
#endif // CLSID_DEFINED

#define MIDL_DEFINE_GUID(type,name,l,w1,w2,b1,b2,b3,b4,b5,b6,b7,b8) \
        EXTERN_C __declspec(selectany) const type name = {l,w1,w2,{b1,b2,b3,b4,b5,b6,b7,b8}}

#endif // !_MIDL_USE_GUIDDEF_

MIDL_DEFINE_GUID(IID, LIBID_BROWSERENGINELib,0x6EE45698,0x21BA,0x420D,0xAD,0x40,0x1B,0x54,0x76,0x99,0xBE,0xFB);


MIDL_DEFINE_GUID(IID, IID_IFEBrowserEngine2,0xEE883B17,0x0778,0x4B18,0xA1,0x2B,0xE4,0x4C,0x0D,0x29,0x84,0x12);


MIDL_DEFINE_GUID(IID, IID_IFEBrowserInstance2,0xA6759E9F,0x2CA1,0x4A04,0xAF,0x23,0x16,0x58,0x67,0x3E,0x30,0xB5);


MIDL_DEFINE_GUID(CLSID, CLSID_FEBrowserEngine2,0x2B2CC8B0,0x2DC0,0x48C6,0xB6,0xFD,0xC0,0x78,0x20,0xA6,0x47,0x7E);


MIDL_DEFINE_GUID(CLSID, CLSID_FEBrowserInstance2,0x812A58AA,0x39E8,0x476E,0xBE,0xED,0x00,0xD7,0x9B,0x76,0x94,0x0B);

#undef MIDL_DEFINE_GUID

#ifdef __cplusplus
}
#endif



