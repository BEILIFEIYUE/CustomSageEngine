

/* this ALWAYS GENERATED file contains the definitions for the interfaces */


 /* File created by MIDL compiler version 8.01.0628 */
/* at Mon Jan 18 22:14:07 2038
 */
/* Compiler settings for C:/personal/GeneralsGameCode/EngineCore/Libraries/Source/EABrowserEngine\BrowserEngine.idl:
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


#ifndef __BrowserEngine_h__
#define __BrowserEngine_h__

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

#ifndef __IFEBrowserEngine2_FWD_DEFINED__
#define __IFEBrowserEngine2_FWD_DEFINED__
typedef interface IFEBrowserEngine2 IFEBrowserEngine2;

#endif 	/* __IFEBrowserEngine2_FWD_DEFINED__ */


#ifndef __IFEBrowserInstance2_FWD_DEFINED__
#define __IFEBrowserInstance2_FWD_DEFINED__
typedef interface IFEBrowserInstance2 IFEBrowserInstance2;

#endif 	/* __IFEBrowserInstance2_FWD_DEFINED__ */


#ifndef __FEBrowserEngine2_FWD_DEFINED__
#define __FEBrowserEngine2_FWD_DEFINED__

#ifdef __cplusplus
typedef class FEBrowserEngine2 FEBrowserEngine2;
#else
typedef struct FEBrowserEngine2 FEBrowserEngine2;
#endif /* __cplusplus */

#endif 	/* __FEBrowserEngine2_FWD_DEFINED__ */


#ifndef __FEBrowserInstance2_FWD_DEFINED__
#define __FEBrowserInstance2_FWD_DEFINED__

#ifdef __cplusplus
typedef class FEBrowserInstance2 FEBrowserInstance2;
#else
typedef struct FEBrowserInstance2 FEBrowserInstance2;
#endif /* __cplusplus */

#endif 	/* __FEBrowserInstance2_FWD_DEFINED__ */


/* header files for imported files */
#include "oaidl.h"

#ifdef __cplusplus
extern "C"{
#endif 



#ifndef __BROWSERENGINELib_LIBRARY_DEFINED__
#define __BROWSERENGINELib_LIBRARY_DEFINED__

/* library BROWSERENGINELib */
/* [version][uuid] */ 




EXTERN_C const IID LIBID_BROWSERENGINELib;

#ifndef __IFEBrowserEngine2_INTERFACE_DEFINED__
#define __IFEBrowserEngine2_INTERFACE_DEFINED__

/* interface IFEBrowserEngine2 */
/* [object][oleautomation][dual][uuid] */ 


EXTERN_C const IID IID_IFEBrowserEngine2;

#if defined(__cplusplus) && !defined(CINTERFACE)
    
    MIDL_INTERFACE("EE883B17-0778-4B18-A12B-E44C0D298412")
    IFEBrowserEngine2 : public IDispatch
    {
    public:
        virtual /* [id] */ HRESULT STDMETHODCALLTYPE Initialize( 
            long *d3d_device) = 0;
        
        virtual /* [id] */ HRESULT STDMETHODCALLTYPE Shutdown( void) = 0;
        
        virtual /* [id] */ HRESULT STDMETHODCALLTYPE CreateBrowser( 
            BSTR browsername,
            BSTR url,
            long parentwindow,
            int x,
            int y,
            int w,
            int h,
            long option_bitmask,
            IDispatch *gameinterface) = 0;
        
        virtual /* [id] */ HRESULT STDMETHODCALLTYPE DestroyBrowser( 
            BSTR browsername) = 0;
        
        virtual /* [id] */ HRESULT STDMETHODCALLTYPE Navigate( 
            BSTR browsername,
            BSTR url) = 0;
        
        virtual /* [id] */ HRESULT STDMETHODCALLTYPE GetHWND( 
            BSTR browsername,
            /* [retval][out] */ long *hwnd) = 0;
        
        virtual /* [id] */ HRESULT STDMETHODCALLTYPE IsOpen( 
            BSTR browsername,
            /* [retval][out] */ long *IsOpen) = 0;
        
        virtual /* [id] */ HRESULT STDMETHODCALLTYPE D3DRender( 
            int backbufferindex) = 0;
        
        virtual /* [id] */ HRESULT STDMETHODCALLTYPE D3DUpdate( void) = 0;
        
        virtual /* [id] */ HRESULT STDMETHODCALLTYPE GetUpdateRate( 
            /* [in] */ BSTR browsername,
            /* [retval][out] */ long *pVal) = 0;
        
        virtual /* [id] */ HRESULT STDMETHODCALLTYPE SetUpdateRate( 
            /* [in] */ BSTR browsername,
            /* [in] */ long pVal) = 0;
        
        virtual /* [propget][id] */ HRESULT STDMETHODCALLTYPE get_BadPageURL( 
            /* [retval][out] */ BSTR *pRate) = 0;
        
        virtual /* [propput][id] */ HRESULT STDMETHODCALLTYPE put_BadPageURL( 
            /* [in] */ BSTR pRate) = 0;
        
        virtual /* [propget][id] */ HRESULT STDMETHODCALLTYPE get_LoadingPageURL( 
            /* [retval][out] */ BSTR *pRate) = 0;
        
        virtual /* [propput][id] */ HRESULT STDMETHODCALLTYPE put_LoadingPageURL( 
            /* [in] */ BSTR pRate) = 0;
        
        virtual /* [propget][id] */ HRESULT STDMETHODCALLTYPE get_MouseFileName( 
            /* [retval][out] */ BSTR *pRate) = 0;
        
        virtual /* [propput][id] */ HRESULT STDMETHODCALLTYPE put_MouseFileName( 
            /* [in] */ BSTR pRate) = 0;
        
        virtual /* [propget][id] */ HRESULT STDMETHODCALLTYPE get_MouseBusyFileName( 
            /* [retval][out] */ BSTR *pRate) = 0;
        
        virtual /* [propput][id] */ HRESULT STDMETHODCALLTYPE put_MouseBusyFileName( 
            /* [in] */ BSTR pRate) = 0;
        
    };
    
    
#else 	/* C style interface */

    typedef struct IFEBrowserEngine2Vtbl
    {
        BEGIN_INTERFACE
        
        DECLSPEC_XFGVIRT(IUnknown, QueryInterface)
        HRESULT ( STDMETHODCALLTYPE *QueryInterface )( 
            IFEBrowserEngine2 * This,
            /* [in] */ REFIID riid,
            /* [annotation][iid_is][out] */ 
            _COM_Outptr_  void **ppvObject);
        
        DECLSPEC_XFGVIRT(IUnknown, AddRef)
        ULONG ( STDMETHODCALLTYPE *AddRef )( 
            IFEBrowserEngine2 * This);
        
        DECLSPEC_XFGVIRT(IUnknown, Release)
        ULONG ( STDMETHODCALLTYPE *Release )( 
            IFEBrowserEngine2 * This);
        
        DECLSPEC_XFGVIRT(IDispatch, GetTypeInfoCount)
        HRESULT ( STDMETHODCALLTYPE *GetTypeInfoCount )( 
            IFEBrowserEngine2 * This,
            /* [out] */ UINT *pctinfo);
        
        DECLSPEC_XFGVIRT(IDispatch, GetTypeInfo)
        HRESULT ( STDMETHODCALLTYPE *GetTypeInfo )( 
            IFEBrowserEngine2 * This,
            /* [in] */ UINT iTInfo,
            /* [in] */ LCID lcid,
            /* [out] */ ITypeInfo **ppTInfo);
        
        DECLSPEC_XFGVIRT(IDispatch, GetIDsOfNames)
        HRESULT ( STDMETHODCALLTYPE *GetIDsOfNames )( 
            IFEBrowserEngine2 * This,
            /* [in] */ REFIID riid,
            /* [size_is][in] */ LPOLESTR *rgszNames,
            /* [range][in] */ UINT cNames,
            /* [in] */ LCID lcid,
            /* [size_is][out] */ DISPID *rgDispId);
        
        DECLSPEC_XFGVIRT(IDispatch, Invoke)
        /* [local] */ HRESULT ( STDMETHODCALLTYPE *Invoke )( 
            IFEBrowserEngine2 * This,
            /* [annotation][in] */ 
            _In_  DISPID dispIdMember,
            /* [annotation][in] */ 
            _In_  REFIID riid,
            /* [annotation][in] */ 
            _In_  LCID lcid,
            /* [annotation][in] */ 
            _In_  WORD wFlags,
            /* [annotation][out][in] */ 
            _In_  DISPPARAMS *pDispParams,
            /* [annotation][out] */ 
            _Out_opt_  VARIANT *pVarResult,
            /* [annotation][out] */ 
            _Out_opt_  EXCEPINFO *pExcepInfo,
            /* [annotation][out] */ 
            _Out_opt_  UINT *puArgErr);
        
        DECLSPEC_XFGVIRT(IFEBrowserEngine2, Initialize)
        /* [id] */ HRESULT ( STDMETHODCALLTYPE *Initialize )( 
            IFEBrowserEngine2 * This,
            long *d3d_device);
        
        DECLSPEC_XFGVIRT(IFEBrowserEngine2, Shutdown)
        /* [id] */ HRESULT ( STDMETHODCALLTYPE *Shutdown )( 
            IFEBrowserEngine2 * This);
        
        DECLSPEC_XFGVIRT(IFEBrowserEngine2, CreateBrowser)
        /* [id] */ HRESULT ( STDMETHODCALLTYPE *CreateBrowser )( 
            IFEBrowserEngine2 * This,
            BSTR browsername,
            BSTR url,
            long parentwindow,
            int x,
            int y,
            int w,
            int h,
            long option_bitmask,
            IDispatch *gameinterface);
        
        DECLSPEC_XFGVIRT(IFEBrowserEngine2, DestroyBrowser)
        /* [id] */ HRESULT ( STDMETHODCALLTYPE *DestroyBrowser )( 
            IFEBrowserEngine2 * This,
            BSTR browsername);
        
        DECLSPEC_XFGVIRT(IFEBrowserEngine2, Navigate)
        /* [id] */ HRESULT ( STDMETHODCALLTYPE *Navigate )( 
            IFEBrowserEngine2 * This,
            BSTR browsername,
            BSTR url);
        
        DECLSPEC_XFGVIRT(IFEBrowserEngine2, GetHWND)
        /* [id] */ HRESULT ( STDMETHODCALLTYPE *GetHWND )( 
            IFEBrowserEngine2 * This,
            BSTR browsername,
            /* [retval][out] */ long *hwnd);
        
        DECLSPEC_XFGVIRT(IFEBrowserEngine2, IsOpen)
        /* [id] */ HRESULT ( STDMETHODCALLTYPE *IsOpen )( 
            IFEBrowserEngine2 * This,
            BSTR browsername,
            /* [retval][out] */ long *IsOpen);
        
        DECLSPEC_XFGVIRT(IFEBrowserEngine2, D3DRender)
        /* [id] */ HRESULT ( STDMETHODCALLTYPE *D3DRender )( 
            IFEBrowserEngine2 * This,
            int backbufferindex);
        
        DECLSPEC_XFGVIRT(IFEBrowserEngine2, D3DUpdate)
        /* [id] */ HRESULT ( STDMETHODCALLTYPE *D3DUpdate )( 
            IFEBrowserEngine2 * This);
        
        DECLSPEC_XFGVIRT(IFEBrowserEngine2, GetUpdateRate)
        /* [id] */ HRESULT ( STDMETHODCALLTYPE *GetUpdateRate )( 
            IFEBrowserEngine2 * This,
            /* [in] */ BSTR browsername,
            /* [retval][out] */ long *pVal);
        
        DECLSPEC_XFGVIRT(IFEBrowserEngine2, SetUpdateRate)
        /* [id] */ HRESULT ( STDMETHODCALLTYPE *SetUpdateRate )( 
            IFEBrowserEngine2 * This,
            /* [in] */ BSTR browsername,
            /* [in] */ long pVal);
        
        DECLSPEC_XFGVIRT(IFEBrowserEngine2, get_BadPageURL)
        /* [propget][id] */ HRESULT ( STDMETHODCALLTYPE *get_BadPageURL )( 
            IFEBrowserEngine2 * This,
            /* [retval][out] */ BSTR *pRate);
        
        DECLSPEC_XFGVIRT(IFEBrowserEngine2, put_BadPageURL)
        /* [propput][id] */ HRESULT ( STDMETHODCALLTYPE *put_BadPageURL )( 
            IFEBrowserEngine2 * This,
            /* [in] */ BSTR pRate);
        
        DECLSPEC_XFGVIRT(IFEBrowserEngine2, get_LoadingPageURL)
        /* [propget][id] */ HRESULT ( STDMETHODCALLTYPE *get_LoadingPageURL )( 
            IFEBrowserEngine2 * This,
            /* [retval][out] */ BSTR *pRate);
        
        DECLSPEC_XFGVIRT(IFEBrowserEngine2, put_LoadingPageURL)
        /* [propput][id] */ HRESULT ( STDMETHODCALLTYPE *put_LoadingPageURL )( 
            IFEBrowserEngine2 * This,
            /* [in] */ BSTR pRate);
        
        DECLSPEC_XFGVIRT(IFEBrowserEngine2, get_MouseFileName)
        /* [propget][id] */ HRESULT ( STDMETHODCALLTYPE *get_MouseFileName )( 
            IFEBrowserEngine2 * This,
            /* [retval][out] */ BSTR *pRate);
        
        DECLSPEC_XFGVIRT(IFEBrowserEngine2, put_MouseFileName)
        /* [propput][id] */ HRESULT ( STDMETHODCALLTYPE *put_MouseFileName )( 
            IFEBrowserEngine2 * This,
            /* [in] */ BSTR pRate);
        
        DECLSPEC_XFGVIRT(IFEBrowserEngine2, get_MouseBusyFileName)
        /* [propget][id] */ HRESULT ( STDMETHODCALLTYPE *get_MouseBusyFileName )( 
            IFEBrowserEngine2 * This,
            /* [retval][out] */ BSTR *pRate);
        
        DECLSPEC_XFGVIRT(IFEBrowserEngine2, put_MouseBusyFileName)
        /* [propput][id] */ HRESULT ( STDMETHODCALLTYPE *put_MouseBusyFileName )( 
            IFEBrowserEngine2 * This,
            /* [in] */ BSTR pRate);
        
        END_INTERFACE
    } IFEBrowserEngine2Vtbl;

    interface IFEBrowserEngine2
    {
        CONST_VTBL struct IFEBrowserEngine2Vtbl *lpVtbl;
    };

    

#ifdef COBJMACROS


#define IFEBrowserEngine2_QueryInterface(This,riid,ppvObject)	\
    ( (This)->lpVtbl -> QueryInterface(This,riid,ppvObject) ) 

#define IFEBrowserEngine2_AddRef(This)	\
    ( (This)->lpVtbl -> AddRef(This) ) 

#define IFEBrowserEngine2_Release(This)	\
    ( (This)->lpVtbl -> Release(This) ) 


#define IFEBrowserEngine2_GetTypeInfoCount(This,pctinfo)	\
    ( (This)->lpVtbl -> GetTypeInfoCount(This,pctinfo) ) 

#define IFEBrowserEngine2_GetTypeInfo(This,iTInfo,lcid,ppTInfo)	\
    ( (This)->lpVtbl -> GetTypeInfo(This,iTInfo,lcid,ppTInfo) ) 

#define IFEBrowserEngine2_GetIDsOfNames(This,riid,rgszNames,cNames,lcid,rgDispId)	\
    ( (This)->lpVtbl -> GetIDsOfNames(This,riid,rgszNames,cNames,lcid,rgDispId) ) 

#define IFEBrowserEngine2_Invoke(This,dispIdMember,riid,lcid,wFlags,pDispParams,pVarResult,pExcepInfo,puArgErr)	\
    ( (This)->lpVtbl -> Invoke(This,dispIdMember,riid,lcid,wFlags,pDispParams,pVarResult,pExcepInfo,puArgErr) ) 


#define IFEBrowserEngine2_Initialize(This,d3d_device)	\
    ( (This)->lpVtbl -> Initialize(This,d3d_device) ) 

#define IFEBrowserEngine2_Shutdown(This)	\
    ( (This)->lpVtbl -> Shutdown(This) ) 

#define IFEBrowserEngine2_CreateBrowser(This,browsername,url,parentwindow,x,y,w,h,option_bitmask,gameinterface)	\
    ( (This)->lpVtbl -> CreateBrowser(This,browsername,url,parentwindow,x,y,w,h,option_bitmask,gameinterface) ) 

#define IFEBrowserEngine2_DestroyBrowser(This,browsername)	\
    ( (This)->lpVtbl -> DestroyBrowser(This,browsername) ) 

#define IFEBrowserEngine2_Navigate(This,browsername,url)	\
    ( (This)->lpVtbl -> Navigate(This,browsername,url) ) 

#define IFEBrowserEngine2_GetHWND(This,browsername,hwnd)	\
    ( (This)->lpVtbl -> GetHWND(This,browsername,hwnd) ) 

#define IFEBrowserEngine2_IsOpen(This,browsername,IsOpen)	\
    ( (This)->lpVtbl -> IsOpen(This,browsername,IsOpen) ) 

#define IFEBrowserEngine2_D3DRender(This,backbufferindex)	\
    ( (This)->lpVtbl -> D3DRender(This,backbufferindex) ) 

#define IFEBrowserEngine2_D3DUpdate(This)	\
    ( (This)->lpVtbl -> D3DUpdate(This) ) 

#define IFEBrowserEngine2_GetUpdateRate(This,browsername,pVal)	\
    ( (This)->lpVtbl -> GetUpdateRate(This,browsername,pVal) ) 

#define IFEBrowserEngine2_SetUpdateRate(This,browsername,pVal)	\
    ( (This)->lpVtbl -> SetUpdateRate(This,browsername,pVal) ) 

#define IFEBrowserEngine2_get_BadPageURL(This,pRate)	\
    ( (This)->lpVtbl -> get_BadPageURL(This,pRate) ) 

#define IFEBrowserEngine2_put_BadPageURL(This,pRate)	\
    ( (This)->lpVtbl -> put_BadPageURL(This,pRate) ) 

#define IFEBrowserEngine2_get_LoadingPageURL(This,pRate)	\
    ( (This)->lpVtbl -> get_LoadingPageURL(This,pRate) ) 

#define IFEBrowserEngine2_put_LoadingPageURL(This,pRate)	\
    ( (This)->lpVtbl -> put_LoadingPageURL(This,pRate) ) 

#define IFEBrowserEngine2_get_MouseFileName(This,pRate)	\
    ( (This)->lpVtbl -> get_MouseFileName(This,pRate) ) 

#define IFEBrowserEngine2_put_MouseFileName(This,pRate)	\
    ( (This)->lpVtbl -> put_MouseFileName(This,pRate) ) 

#define IFEBrowserEngine2_get_MouseBusyFileName(This,pRate)	\
    ( (This)->lpVtbl -> get_MouseBusyFileName(This,pRate) ) 

#define IFEBrowserEngine2_put_MouseBusyFileName(This,pRate)	\
    ( (This)->lpVtbl -> put_MouseBusyFileName(This,pRate) ) 

#endif /* COBJMACROS */


#endif 	/* C style interface */




#endif 	/* __IFEBrowserEngine2_INTERFACE_DEFINED__ */


#ifndef __IFEBrowserInstance2_INTERFACE_DEFINED__
#define __IFEBrowserInstance2_INTERFACE_DEFINED__

/* interface IFEBrowserInstance2 */
/* [object][oleautomation][dual][uuid] */ 


EXTERN_C const IID IID_IFEBrowserInstance2;

#if defined(__cplusplus) && !defined(CINTERFACE)
    
    MIDL_INTERFACE("A6759E9F-2CA1-4A04-AF23-1658673E30B5")
    IFEBrowserInstance2 : public IDispatch
    {
    public:
        virtual /* [id] */ HRESULT STDMETHODCALLTYPE Navigate( 
            BSTR url) = 0;
        
        virtual /* [id] */ HRESULT STDMETHODCALLTYPE RequestURL( 
            /* [in] */ VARIANT requesttype,
            /* [in] */ BSTR url,
            /* [in] */ BSTR formdata,
            /* [in] */ BSTR extradata,
            /* [in] */ VARIANT callback,
            /* [retval][out] */ VARIANT *result) = 0;
        
        virtual /* [id] */ HRESULT STDMETHODCALLTYPE CloseBrowser( void) = 0;
        
        virtual /* [propget][id] */ HRESULT STDMETHODCALLTYPE get_EngineVersion( 
            /* [retval][out] */ VARIANT *pVal) = 0;
        
        virtual /* [propget][id] */ HRESULT STDMETHODCALLTYPE get_gameinterface( 
            /* [retval][out] */ IDispatch **pVal) = 0;
        
        virtual /* [propget][id] */ HRESULT STDMETHODCALLTYPE get_CommandLineArgs( 
            /* [retval][out] */ VARIANT *pVal) = 0;
        
        virtual /* [propget][id] */ HRESULT STDMETHODCALLTYPE get_IsReleaseBuild( 
            /* [retval][out] */ long *pVal) = 0;
        
        virtual /* [propget][id] */ HRESULT STDMETHODCALLTYPE get_InstallFolder( 
            /* [retval][out] */ BSTR *pVal) = 0;
        
        virtual /* [propget][id] */ HRESULT STDMETHODCALLTYPE get_hwnd( 
            /* [retval][out] */ long *pHwnd) = 0;
        
        virtual /* [propget][id] */ HRESULT STDMETHODCALLTYPE get_UpdateRate( 
            /* [retval][out] */ long *pRate) = 0;
        
        virtual /* [propput][id] */ HRESULT STDMETHODCALLTYPE put_UpdateRate( 
            /* [in] */ long pRate) = 0;
        
        virtual /* [propget][id] */ HRESULT STDMETHODCALLTYPE get_Name( 
            /* [retval][out] */ BSTR *pVal) = 0;
        
        virtual /* [propget][id] */ HRESULT STDMETHODCALLTYPE get_SysInfo_OS( 
            /* [retval][out] */ BSTR *pVal) = 0;
        
        virtual /* [propget][id] */ HRESULT STDMETHODCALLTYPE get_SysInfo_RAM( 
            /* [retval][out] */ long *pVal) = 0;
        
        virtual /* [propget][id] */ HRESULT STDMETHODCALLTYPE get_SysInfo_CPUType( 
            /* [retval][out] */ BSTR *pVal) = 0;
        
        virtual /* [propget][id] */ HRESULT STDMETHODCALLTYPE get_SysInfo_CPUSpeed( 
            /* [retval][out] */ long *pVal) = 0;
        
        virtual /* [propget][id] */ HRESULT STDMETHODCALLTYPE get_SysInfo_XRes( 
            /* [retval][out] */ long *pVal) = 0;
        
        virtual /* [propget][id] */ HRESULT STDMETHODCALLTYPE get_SysInfo_YRes( 
            /* [retval][out] */ long *pVal) = 0;
        
        virtual /* [propget][id] */ HRESULT STDMETHODCALLTYPE get_SysInfo_VideoAdapter( 
            /* [retval][out] */ BSTR *pVal) = 0;
        
    };
    
    
#else 	/* C style interface */

    typedef struct IFEBrowserInstance2Vtbl
    {
        BEGIN_INTERFACE
        
        DECLSPEC_XFGVIRT(IUnknown, QueryInterface)
        HRESULT ( STDMETHODCALLTYPE *QueryInterface )( 
            IFEBrowserInstance2 * This,
            /* [in] */ REFIID riid,
            /* [annotation][iid_is][out] */ 
            _COM_Outptr_  void **ppvObject);
        
        DECLSPEC_XFGVIRT(IUnknown, AddRef)
        ULONG ( STDMETHODCALLTYPE *AddRef )( 
            IFEBrowserInstance2 * This);
        
        DECLSPEC_XFGVIRT(IUnknown, Release)
        ULONG ( STDMETHODCALLTYPE *Release )( 
            IFEBrowserInstance2 * This);
        
        DECLSPEC_XFGVIRT(IDispatch, GetTypeInfoCount)
        HRESULT ( STDMETHODCALLTYPE *GetTypeInfoCount )( 
            IFEBrowserInstance2 * This,
            /* [out] */ UINT *pctinfo);
        
        DECLSPEC_XFGVIRT(IDispatch, GetTypeInfo)
        HRESULT ( STDMETHODCALLTYPE *GetTypeInfo )( 
            IFEBrowserInstance2 * This,
            /* [in] */ UINT iTInfo,
            /* [in] */ LCID lcid,
            /* [out] */ ITypeInfo **ppTInfo);
        
        DECLSPEC_XFGVIRT(IDispatch, GetIDsOfNames)
        HRESULT ( STDMETHODCALLTYPE *GetIDsOfNames )( 
            IFEBrowserInstance2 * This,
            /* [in] */ REFIID riid,
            /* [size_is][in] */ LPOLESTR *rgszNames,
            /* [range][in] */ UINT cNames,
            /* [in] */ LCID lcid,
            /* [size_is][out] */ DISPID *rgDispId);
        
        DECLSPEC_XFGVIRT(IDispatch, Invoke)
        /* [local] */ HRESULT ( STDMETHODCALLTYPE *Invoke )( 
            IFEBrowserInstance2 * This,
            /* [annotation][in] */ 
            _In_  DISPID dispIdMember,
            /* [annotation][in] */ 
            _In_  REFIID riid,
            /* [annotation][in] */ 
            _In_  LCID lcid,
            /* [annotation][in] */ 
            _In_  WORD wFlags,
            /* [annotation][out][in] */ 
            _In_  DISPPARAMS *pDispParams,
            /* [annotation][out] */ 
            _Out_opt_  VARIANT *pVarResult,
            /* [annotation][out] */ 
            _Out_opt_  EXCEPINFO *pExcepInfo,
            /* [annotation][out] */ 
            _Out_opt_  UINT *puArgErr);
        
        DECLSPEC_XFGVIRT(IFEBrowserInstance2, Navigate)
        /* [id] */ HRESULT ( STDMETHODCALLTYPE *Navigate )( 
            IFEBrowserInstance2 * This,
            BSTR url);
        
        DECLSPEC_XFGVIRT(IFEBrowserInstance2, RequestURL)
        /* [id] */ HRESULT ( STDMETHODCALLTYPE *RequestURL )( 
            IFEBrowserInstance2 * This,
            /* [in] */ VARIANT requesttype,
            /* [in] */ BSTR url,
            /* [in] */ BSTR formdata,
            /* [in] */ BSTR extradata,
            /* [in] */ VARIANT callback,
            /* [retval][out] */ VARIANT *result);
        
        DECLSPEC_XFGVIRT(IFEBrowserInstance2, CloseBrowser)
        /* [id] */ HRESULT ( STDMETHODCALLTYPE *CloseBrowser )( 
            IFEBrowserInstance2 * This);
        
        DECLSPEC_XFGVIRT(IFEBrowserInstance2, get_EngineVersion)
        /* [propget][id] */ HRESULT ( STDMETHODCALLTYPE *get_EngineVersion )( 
            IFEBrowserInstance2 * This,
            /* [retval][out] */ VARIANT *pVal);
        
        DECLSPEC_XFGVIRT(IFEBrowserInstance2, get_gameinterface)
        /* [propget][id] */ HRESULT ( STDMETHODCALLTYPE *get_gameinterface )( 
            IFEBrowserInstance2 * This,
            /* [retval][out] */ IDispatch **pVal);
        
        DECLSPEC_XFGVIRT(IFEBrowserInstance2, get_CommandLineArgs)
        /* [propget][id] */ HRESULT ( STDMETHODCALLTYPE *get_CommandLineArgs )( 
            IFEBrowserInstance2 * This,
            /* [retval][out] */ VARIANT *pVal);
        
        DECLSPEC_XFGVIRT(IFEBrowserInstance2, get_IsReleaseBuild)
        /* [propget][id] */ HRESULT ( STDMETHODCALLTYPE *get_IsReleaseBuild )( 
            IFEBrowserInstance2 * This,
            /* [retval][out] */ long *pVal);
        
        DECLSPEC_XFGVIRT(IFEBrowserInstance2, get_InstallFolder)
        /* [propget][id] */ HRESULT ( STDMETHODCALLTYPE *get_InstallFolder )( 
            IFEBrowserInstance2 * This,
            /* [retval][out] */ BSTR *pVal);
        
        DECLSPEC_XFGVIRT(IFEBrowserInstance2, get_hwnd)
        /* [propget][id] */ HRESULT ( STDMETHODCALLTYPE *get_hwnd )( 
            IFEBrowserInstance2 * This,
            /* [retval][out] */ long *pHwnd);
        
        DECLSPEC_XFGVIRT(IFEBrowserInstance2, get_UpdateRate)
        /* [propget][id] */ HRESULT ( STDMETHODCALLTYPE *get_UpdateRate )( 
            IFEBrowserInstance2 * This,
            /* [retval][out] */ long *pRate);
        
        DECLSPEC_XFGVIRT(IFEBrowserInstance2, put_UpdateRate)
        /* [propput][id] */ HRESULT ( STDMETHODCALLTYPE *put_UpdateRate )( 
            IFEBrowserInstance2 * This,
            /* [in] */ long pRate);
        
        DECLSPEC_XFGVIRT(IFEBrowserInstance2, get_Name)
        /* [propget][id] */ HRESULT ( STDMETHODCALLTYPE *get_Name )( 
            IFEBrowserInstance2 * This,
            /* [retval][out] */ BSTR *pVal);
        
        DECLSPEC_XFGVIRT(IFEBrowserInstance2, get_SysInfo_OS)
        /* [propget][id] */ HRESULT ( STDMETHODCALLTYPE *get_SysInfo_OS )( 
            IFEBrowserInstance2 * This,
            /* [retval][out] */ BSTR *pVal);
        
        DECLSPEC_XFGVIRT(IFEBrowserInstance2, get_SysInfo_RAM)
        /* [propget][id] */ HRESULT ( STDMETHODCALLTYPE *get_SysInfo_RAM )( 
            IFEBrowserInstance2 * This,
            /* [retval][out] */ long *pVal);
        
        DECLSPEC_XFGVIRT(IFEBrowserInstance2, get_SysInfo_CPUType)
        /* [propget][id] */ HRESULT ( STDMETHODCALLTYPE *get_SysInfo_CPUType )( 
            IFEBrowserInstance2 * This,
            /* [retval][out] */ BSTR *pVal);
        
        DECLSPEC_XFGVIRT(IFEBrowserInstance2, get_SysInfo_CPUSpeed)
        /* [propget][id] */ HRESULT ( STDMETHODCALLTYPE *get_SysInfo_CPUSpeed )( 
            IFEBrowserInstance2 * This,
            /* [retval][out] */ long *pVal);
        
        DECLSPEC_XFGVIRT(IFEBrowserInstance2, get_SysInfo_XRes)
        /* [propget][id] */ HRESULT ( STDMETHODCALLTYPE *get_SysInfo_XRes )( 
            IFEBrowserInstance2 * This,
            /* [retval][out] */ long *pVal);
        
        DECLSPEC_XFGVIRT(IFEBrowserInstance2, get_SysInfo_YRes)
        /* [propget][id] */ HRESULT ( STDMETHODCALLTYPE *get_SysInfo_YRes )( 
            IFEBrowserInstance2 * This,
            /* [retval][out] */ long *pVal);
        
        DECLSPEC_XFGVIRT(IFEBrowserInstance2, get_SysInfo_VideoAdapter)
        /* [propget][id] */ HRESULT ( STDMETHODCALLTYPE *get_SysInfo_VideoAdapter )( 
            IFEBrowserInstance2 * This,
            /* [retval][out] */ BSTR *pVal);
        
        END_INTERFACE
    } IFEBrowserInstance2Vtbl;

    interface IFEBrowserInstance2
    {
        CONST_VTBL struct IFEBrowserInstance2Vtbl *lpVtbl;
    };

    

#ifdef COBJMACROS


#define IFEBrowserInstance2_QueryInterface(This,riid,ppvObject)	\
    ( (This)->lpVtbl -> QueryInterface(This,riid,ppvObject) ) 

#define IFEBrowserInstance2_AddRef(This)	\
    ( (This)->lpVtbl -> AddRef(This) ) 

#define IFEBrowserInstance2_Release(This)	\
    ( (This)->lpVtbl -> Release(This) ) 


#define IFEBrowserInstance2_GetTypeInfoCount(This,pctinfo)	\
    ( (This)->lpVtbl -> GetTypeInfoCount(This,pctinfo) ) 

#define IFEBrowserInstance2_GetTypeInfo(This,iTInfo,lcid,ppTInfo)	\
    ( (This)->lpVtbl -> GetTypeInfo(This,iTInfo,lcid,ppTInfo) ) 

#define IFEBrowserInstance2_GetIDsOfNames(This,riid,rgszNames,cNames,lcid,rgDispId)	\
    ( (This)->lpVtbl -> GetIDsOfNames(This,riid,rgszNames,cNames,lcid,rgDispId) ) 

#define IFEBrowserInstance2_Invoke(This,dispIdMember,riid,lcid,wFlags,pDispParams,pVarResult,pExcepInfo,puArgErr)	\
    ( (This)->lpVtbl -> Invoke(This,dispIdMember,riid,lcid,wFlags,pDispParams,pVarResult,pExcepInfo,puArgErr) ) 


#define IFEBrowserInstance2_Navigate(This,url)	\
    ( (This)->lpVtbl -> Navigate(This,url) ) 

#define IFEBrowserInstance2_RequestURL(This,requesttype,url,formdata,extradata,callback,result)	\
    ( (This)->lpVtbl -> RequestURL(This,requesttype,url,formdata,extradata,callback,result) ) 

#define IFEBrowserInstance2_CloseBrowser(This)	\
    ( (This)->lpVtbl -> CloseBrowser(This) ) 

#define IFEBrowserInstance2_get_EngineVersion(This,pVal)	\
    ( (This)->lpVtbl -> get_EngineVersion(This,pVal) ) 

#define IFEBrowserInstance2_get_gameinterface(This,pVal)	\
    ( (This)->lpVtbl -> get_gameinterface(This,pVal) ) 

#define IFEBrowserInstance2_get_CommandLineArgs(This,pVal)	\
    ( (This)->lpVtbl -> get_CommandLineArgs(This,pVal) ) 

#define IFEBrowserInstance2_get_IsReleaseBuild(This,pVal)	\
    ( (This)->lpVtbl -> get_IsReleaseBuild(This,pVal) ) 

#define IFEBrowserInstance2_get_InstallFolder(This,pVal)	\
    ( (This)->lpVtbl -> get_InstallFolder(This,pVal) ) 

#define IFEBrowserInstance2_get_hwnd(This,pHwnd)	\
    ( (This)->lpVtbl -> get_hwnd(This,pHwnd) ) 

#define IFEBrowserInstance2_get_UpdateRate(This,pRate)	\
    ( (This)->lpVtbl -> get_UpdateRate(This,pRate) ) 

#define IFEBrowserInstance2_put_UpdateRate(This,pRate)	\
    ( (This)->lpVtbl -> put_UpdateRate(This,pRate) ) 

#define IFEBrowserInstance2_get_Name(This,pVal)	\
    ( (This)->lpVtbl -> get_Name(This,pVal) ) 

#define IFEBrowserInstance2_get_SysInfo_OS(This,pVal)	\
    ( (This)->lpVtbl -> get_SysInfo_OS(This,pVal) ) 

#define IFEBrowserInstance2_get_SysInfo_RAM(This,pVal)	\
    ( (This)->lpVtbl -> get_SysInfo_RAM(This,pVal) ) 

#define IFEBrowserInstance2_get_SysInfo_CPUType(This,pVal)	\
    ( (This)->lpVtbl -> get_SysInfo_CPUType(This,pVal) ) 

#define IFEBrowserInstance2_get_SysInfo_CPUSpeed(This,pVal)	\
    ( (This)->lpVtbl -> get_SysInfo_CPUSpeed(This,pVal) ) 

#define IFEBrowserInstance2_get_SysInfo_XRes(This,pVal)	\
    ( (This)->lpVtbl -> get_SysInfo_XRes(This,pVal) ) 

#define IFEBrowserInstance2_get_SysInfo_YRes(This,pVal)	\
    ( (This)->lpVtbl -> get_SysInfo_YRes(This,pVal) ) 

#define IFEBrowserInstance2_get_SysInfo_VideoAdapter(This,pVal)	\
    ( (This)->lpVtbl -> get_SysInfo_VideoAdapter(This,pVal) ) 

#endif /* COBJMACROS */


#endif 	/* C style interface */




#endif 	/* __IFEBrowserInstance2_INTERFACE_DEFINED__ */


EXTERN_C const CLSID CLSID_FEBrowserEngine2;

#ifdef __cplusplus

class DECLSPEC_UUID("2B2CC8B0-2DC0-48C6-B6FD-C07820A6477E")
FEBrowserEngine2;
#endif

EXTERN_C const CLSID CLSID_FEBrowserInstance2;

#ifdef __cplusplus

class DECLSPEC_UUID("812A58AA-39E8-476E-BEED-00D79B76940B")
FEBrowserInstance2;
#endif
#endif /* __BROWSERENGINELib_LIBRARY_DEFINED__ */

/* Additional Prototypes for ALL interfaces */

/* end of Additional Prototypes */

#ifdef __cplusplus
}
#endif

#endif


