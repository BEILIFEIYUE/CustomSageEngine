

/* this ALWAYS GENERATED file contains the definitions for the interfaces */


 /* File created by MIDL compiler version 8.01.0628 */
/* at Mon Jan 18 22:14:07 2038
 */
/* Compiler settings for C:/personal/GeneralsGameCode/EngineCore/Libraries/Source/EABrowserDispatch\BrowserDispatch.idl:
    Oicf, W1, Zp8, env=Win64 (32b run), target_arch=AMD64 8.01.0628 
    protocol : dce , ms_ext, c_ext, robust
    error checks: allocation ref bounds_check enum stub_data 
    VC __declspec() decoration level: 
         __declspec(uuid()), __declspec(selectany), __declspec(novtable)
         DECLSPEC_UUID(), MIDL_INTERFACE()
*/
/* @@MIDL_FILE_HEADING(  ) */

#pragma warning( disable: 4049 )  /* more than 64k source lines */


/* verify that the <rpcndr.h> version is high enough to compile this file*/
#ifndef __REQUIRED_RPCNDR_H_VERSION__
#define __REQUIRED_RPCNDR_H_VERSION__ 475
#endif

#include "rpc.h"
#include "rpcndr.h"

#ifndef __RPCNDR_H_VERSION__
#error this stub requires an updated version of <rpcndr.h>
#endif /* __RPCNDR_H_VERSION__ */


#ifndef __BrowserDispatch_h__
#define __BrowserDispatch_h__

#if defined(_MSC_VER) && (_MSC_VER >= 1020)
#pragma once
#endif

#ifndef DECLSPEC_XFGVIRT
#if defined(_CONTROL_FLOW_GUARD_XFG)
#define DECLSPEC_XFGVIRT(base, func) __declspec(xfg_virtual(base, func))
#else
#define DECLSPEC_XFGVIRT(base, func)
#endif
#endif

/* Forward Declarations */ 

#ifndef __IBrowserDispatch_FWD_DEFINED__
#define __IBrowserDispatch_FWD_DEFINED__
typedef interface IBrowserDispatch IBrowserDispatch;

#endif 	/* __IBrowserDispatch_FWD_DEFINED__ */


/* header files for imported files */
#include "oaidl.h"
#include "ocidl.h"

#ifdef __cplusplus
extern "C"{
#endif 



#ifndef __BROWSERDISPATCHLib_LIBRARY_DEFINED__
#define __BROWSERDISPATCHLib_LIBRARY_DEFINED__

/* library BROWSERDISPATCHLib */
/* [helpstring][version][uuid] */ 


EXTERN_C const IID LIBID_BROWSERDISPATCHLib;

#ifndef __IBrowserDispatch_INTERFACE_DEFINED__
#define __IBrowserDispatch_INTERFACE_DEFINED__

/* interface IBrowserDispatch */
/* [unique][helpstring][dual][uuid][object] */ 


EXTERN_C const IID IID_IBrowserDispatch;

#if defined(__cplusplus) && !defined(CINTERFACE)
    
    MIDL_INTERFACE("BC834510-C5BC-4B90-8C9A-0E4B1998796F")
    IBrowserDispatch : public IUnknown
    {
    public:
        virtual /* [helpstring][id] */ HRESULT STDMETHODCALLTYPE TestMethod( 
            int num1) = 0;
        
    };
    
    
#else 	/* C style interface */

    typedef struct IBrowserDispatchVtbl
    {
        BEGIN_INTERFACE
        
        DECLSPEC_XFGVIRT(IUnknown, QueryInterface)
        HRESULT ( STDMETHODCALLTYPE *QueryInterface )( 
            IBrowserDispatch * This,
            /* [in] */ REFIID riid,
            /* [annotation][iid_is][out] */ 
            _COM_Outptr_  void **ppvObject);
        
        DECLSPEC_XFGVIRT(IUnknown, AddRef)
        ULONG ( STDMETHODCALLTYPE *AddRef )( 
            IBrowserDispatch * This);
        
        DECLSPEC_XFGVIRT(IUnknown, Release)
        ULONG ( STDMETHODCALLTYPE *Release )( 
            IBrowserDispatch * This);
        
        DECLSPEC_XFGVIRT(IBrowserDispatch, TestMethod)
        /* [helpstring][id] */ HRESULT ( STDMETHODCALLTYPE *TestMethod )( 
            IBrowserDispatch * This,
            int num1);
        
        END_INTERFACE
    } IBrowserDispatchVtbl;

    interface IBrowserDispatch
    {
        CONST_VTBL struct IBrowserDispatchVtbl *lpVtbl;
    };

    

#ifdef COBJMACROS


#define IBrowserDispatch_QueryInterface(This,riid,ppvObject)	\
    ( (This)->lpVtbl -> QueryInterface(This,riid,ppvObject) ) 

#define IBrowserDispatch_AddRef(This)	\
    ( (This)->lpVtbl -> AddRef(This) ) 

#define IBrowserDispatch_Release(This)	\
    ( (This)->lpVtbl -> Release(This) ) 


#define IBrowserDispatch_TestMethod(This,num1)	\
    ( (This)->lpVtbl -> TestMethod(This,num1) ) 

#endif /* COBJMACROS */


#endif 	/* C style interface */




#endif 	/* __IBrowserDispatch_INTERFACE_DEFINED__ */

#endif /* __BROWSERDISPATCHLib_LIBRARY_DEFINED__ */

/* Additional Prototypes for ALL interfaces */

/* end of Additional Prototypes */

#ifdef __cplusplus
}
#endif

#endif


