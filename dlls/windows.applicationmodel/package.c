/* WinRT Windows.ApplicationModel Package Implementation
 *
 * Copyright (C) 2023 Mohamad Al-Jaf
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA 02110-1301, USA
 */

#define WIDL_using_Windows_System
#include "private.h"
#include "appmodel.h"
#include "wine/debug.h"

#include "pathcch.h"

WINE_DEFAULT_DEBUG_CHANNEL(model);

struct package_statics
{
    IActivationFactory IActivationFactory_iface;
    IPackageStatics IPackageStatics_iface;
    LONG ref;
};

static inline struct package_statics *impl_from_IActivationFactory( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct package_statics, IActivationFactory_iface );
}

static HRESULT WINAPI factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct package_statics *impl = impl_from_IActivationFactory( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ))
    {
        *out = &impl->IActivationFactory_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IPackageStatics ))
    {
        *out = &impl->IPackageStatics_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI factory_AddRef( IActivationFactory *iface )
{
    struct package_statics *impl = impl_from_IActivationFactory( iface );
    ULONG ref = InterlockedIncrement( &impl->ref );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI factory_Release( IActivationFactory *iface )
{
    struct package_statics *impl = impl_from_IActivationFactory( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    FIXME( "iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids );
    return E_NOTIMPL;
}

static HRESULT WINAPI factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    FIXME( "iface %p, class_name %p stub!\n", iface, class_name );
    return E_NOTIMPL;
}

static HRESULT WINAPI factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p stub!\n", iface, trust_level );
    return E_NOTIMPL;
}

static HRESULT WINAPI factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    FIXME( "iface %p, instance %p stub!\n", iface, instance );
    return E_NOTIMPL;
}

static const struct IActivationFactoryVtbl factory_vtbl =
{
    factory_QueryInterface,
    factory_AddRef,
    factory_Release,
    /* IInspectable methods */
    factory_GetIids,
    factory_GetRuntimeClassName,
    factory_GetTrustLevel,
    /* IActivationFactory methods */
    factory_ActivateInstance,
};

struct storage_folder
{
    IStorageFolder IStorageFolder_iface;
    IStorageItem IStorageItem_iface;
    LONG ref;
};

static inline struct storage_folder *impl_from_IStorageFolder( IStorageFolder *iface )
{
    return CONTAINING_RECORD( iface, struct storage_folder, IStorageFolder_iface );
}

static HRESULT WINAPI storage_folder_QueryInterface( IStorageFolder *iface, REFIID iid, void **out )
{
    struct storage_folder *impl = impl_from_IStorageFolder( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IStorageFolder ))
    {
        *out = &impl->IStorageFolder_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IStorageItem ))
    {
        *out = &impl->IStorageItem_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI storage_folder_AddRef( IStorageFolder *iface )
{
    struct storage_folder *impl = impl_from_IStorageFolder( iface );
    ULONG ref = InterlockedIncrement( &impl->ref );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI storage_folder_Release( IStorageFolder *iface )
{
    struct storage_folder *impl = impl_from_IStorageFolder( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );

    if (!ref) free( impl );
    return ref;
}

static HRESULT WINAPI storage_folder_GetIids( IStorageFolder *iface, ULONG *iid_count, IID **iids )
{
    FIXME( "iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_folder_GetRuntimeClassName( IStorageFolder *iface, HSTRING *class_name )
{
    FIXME( "iface %p, class_name %p stub!\n", iface, class_name );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_folder_GetTrustLevel( IStorageFolder *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p stub!\n", iface, trust_level );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_folder_CreateFileAsyncOverloadDefaultOptions( IStorageFolder *iface, HSTRING name,
                                                                            IAsyncOperation_StorageFile **operation )
{
    FIXME( "iface %p, name %s, operation %p stub!\n", iface, debugstr_hstring(name), operation );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_folder_CreateFileAsync( IStorageFolder *iface, HSTRING name, CreationCollisionOption options,
                                                      IAsyncOperation_StorageFile **operation )
{
    FIXME( "iface %p, name %s, options %d, operation %p stub!\n", iface, debugstr_hstring(name), options, operation );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_folder_CreateFolderAsyncOverloadDefaultOptions( IStorageFolder *iface, HSTRING name,
                                                                              IAsyncOperation_StorageFolder **operation )
{
    FIXME( "iface %p, name %s, operation %p stub!\n", iface, debugstr_hstring(name), operation );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_folder_CreateFolderAsync( IStorageFolder *iface, HSTRING name, CreationCollisionOption options,
                                                        IAsyncOperation_StorageFolder **operation )
{
    FIXME( "iface %p, name %s, options %d, operation %p stub!\n", iface, debugstr_hstring(name), options, operation );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_folder_GetFileAsync( IStorageFolder *iface, HSTRING name, IAsyncOperation_StorageFile **operation )
{
    FIXME( "iface %p, name %s, operation %p stub!\n", iface, debugstr_hstring(name), operation );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_folder_GetFolderAsync( IStorageFolder *iface, HSTRING name, IAsyncOperation_StorageFolder **operation )
{
    FIXME( "iface %p, name %s, operation %p stub!\n", iface, debugstr_hstring(name), operation );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_folder_GetItemAsync( IStorageFolder *iface, HSTRING name, IAsyncOperation_IStorageItem **operation )
{
    FIXME( "iface %p, name %s, operation %p stub!\n", iface, debugstr_hstring(name), operation );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_folder_GetFilesAsyncOverloadDefaultOptionsStartAndCount( IStorageFolder *iface,
                                                                                       IAsyncOperation_IVectorView_StorageFile **operation )
{
    FIXME( "iface %p, operation %p stub!\n", iface, operation );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_folder_GetFoldersAsyncOverloadDefaultOptionsStartAndCount( IStorageFolder *iface,
                                                                                         IAsyncOperation_IVectorView_StorageFolder **operation )
{
    FIXME( "iface %p, operation %p stub!\n", iface, operation );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_folder_GetItemsAsyncOverloadDefaultStartAndCount( IStorageFolder *iface,
                                                                                IAsyncOperation_IVectorView_IStorageItem **operation )
{
    FIXME( "iface %p, operation %p stub!\n", iface, operation );
    return E_NOTIMPL;
}

static const struct IStorageFolderVtbl storage_folder_vtbl =
{
    storage_folder_QueryInterface,
    storage_folder_AddRef,
    storage_folder_Release,
    /* IInspectable methods */
    storage_folder_GetIids,
    storage_folder_GetRuntimeClassName,
    storage_folder_GetTrustLevel,
    /* IStorageFolder methods */
    storage_folder_CreateFileAsyncOverloadDefaultOptions,
    storage_folder_CreateFileAsync,
    storage_folder_CreateFolderAsyncOverloadDefaultOptions,
    storage_folder_CreateFolderAsync,
    storage_folder_GetFileAsync,
    storage_folder_GetFolderAsync,
    storage_folder_GetItemAsync,
    storage_folder_GetFilesAsyncOverloadDefaultOptionsStartAndCount,
    storage_folder_GetFoldersAsyncOverloadDefaultOptionsStartAndCount,
    storage_folder_GetItemsAsyncOverloadDefaultStartAndCount,
};

DEFINE_IINSPECTABLE( storage_item, IStorageItem, struct storage_folder, IStorageFolder_iface )

static HRESULT WINAPI storage_item_RenameAsyncOverloadDefaultOptions( IStorageItem *iface, HSTRING name, IAsyncAction **operation )
{
    FIXME( "iface %p, name %s, operation %p stub!\n", iface, debugstr_hstring(name), operation );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_item_RenameAsync( IStorageItem *iface, HSTRING name, NameCollisionOption option, IAsyncAction **operation )
{
    FIXME( "iface %p, name %s, option %d, operation %p stub!\n", iface, debugstr_hstring(name), option, operation );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_item_DeleteAsyncOverloadDefaultOptions( IStorageItem *iface, IAsyncAction **operation )
{
    FIXME( "iface %p, operation %p stub!\n", iface, operation );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_item_DeleteAsync( IStorageItem *iface, StorageDeleteOption option, IAsyncAction **operation )
{
    FIXME( "iface %p, option %d, operation %p stub!\n", iface, option, operation );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_item_GetBasicPropertiesAsync( IStorageItem *iface, IAsyncOperation_BasicProperties **operation )
{
    FIXME( "iface %p, operation %p stub!\n", iface, operation );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_item_get_Name( IStorageItem *iface, HSTRING *value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_item_get_Path( IStorageItem *iface, HSTRING *value )
{
    WCHAR buffer[MAX_PATH];
    HRESULT hr;

    TRACE( "iface %p, value %p\n", iface, value );

    if (!GetModuleFileNameW( NULL, buffer, MAX_PATH )) return HRESULT_FROM_WIN32( GetLastError() );
    if (FAILED( hr = PathCchRemoveFileSpec( buffer, ARRAY_SIZE(buffer) ) )) return hr;

    return WindowsCreateString( buffer, wcslen(buffer), value );
}

static HRESULT WINAPI storage_item_get_Attributes( IStorageItem *iface, FileAttributes *value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_item_get_DateCreated( IStorageItem *iface, DateTime *value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_item_IsOfType( IStorageItem *iface, StorageItemTypes type, boolean *value )
{
    FIXME( "iface %p, type %d, value %p stub!\n", iface, type, value );
    return E_NOTIMPL;
}

static const struct IStorageItemVtbl storage_item_vtbl =
{
    storage_item_QueryInterface,
    storage_item_AddRef,
    storage_item_Release,
    /* IInspectable methods */
    storage_item_GetIids,
    storage_item_GetRuntimeClassName,
    storage_item_GetTrustLevel,
    /* IStorageItem methods */
    storage_item_RenameAsyncOverloadDefaultOptions,
    storage_item_RenameAsync,
    storage_item_DeleteAsyncOverloadDefaultOptions,
    storage_item_DeleteAsync,
    storage_item_GetBasicPropertiesAsync,
    storage_item_get_Name,
    storage_item_get_Path,
    storage_item_get_Attributes,
    storage_item_get_DateCreated,
    storage_item_IsOfType,
};

struct package_id
{
    IPackageId IPackageId_iface;
    LONG ref;
    PACKAGE_ID *identity;
    WCHAR *full_name, *family_name;
};

static inline struct package_id *impl_from_IPackageId( IPackageId *iface )
{
    return CONTAINING_RECORD( iface, struct package_id, IPackageId_iface );
}

static HRESULT WINAPI package_id_QueryInterface( IPackageId *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    *out = NULL;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IPackageId ))
    {
        *out = iface;
        IPackageId_AddRef( iface );
        return S_OK;
    }
    return E_NOINTERFACE;
}

static ULONG WINAPI package_id_AddRef( IPackageId *iface )
{
    return InterlockedIncrement( &impl_from_IPackageId( iface )->ref );
}

static ULONG WINAPI package_id_Release( IPackageId *iface )
{
    struct package_id *impl = impl_from_IPackageId( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref)
    {
        free( impl->identity );
        free( impl->full_name );
        free( impl->family_name );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI package_id_GetIids( IPackageId *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    if (!count || !iids) return E_INVALIDARG;
    if (!(*iids = CoTaskMemAlloc( sizeof(**iids) ))) return E_OUTOFMEMORY;
    **iids = IID_IPackageId;
    *count = 1;
    return S_OK;
}

static HRESULT WINAPI package_id_GetRuntimeClassName( IPackageId *iface, HSTRING *value )
{
    static const WCHAR name[] = L"Windows.ApplicationModel.PackageId";
    if (!value) return E_INVALIDARG;
    *value = NULL;
    return WindowsCreateString( name, ARRAY_SIZE(name) - 1, value );
}

static HRESULT WINAPI package_id_GetTrustLevel( IPackageId *iface, TrustLevel *value )
{
    if (!value) return E_INVALIDARG;
    *value = BaseTrust;
    return S_OK;
}

#define PACKAGE_ID_STRING_GETTER(name, field) \
static HRESULT WINAPI package_id_get_##name( IPackageId *iface, HSTRING *value ) \
{ \
    struct package_id *impl = impl_from_IPackageId( iface ); \
    if (!value) return E_INVALIDARG; \
    *value = NULL; \
    if (!impl->field) return E_NOTIMPL; \
    return WindowsCreateString( impl->field, wcslen(impl->field), value ); \
}

PACKAGE_ID_STRING_GETTER(Name, identity->name)
PACKAGE_ID_STRING_GETTER(Publisher, identity->publisher)
PACKAGE_ID_STRING_GETTER(PublisherId, identity->publisherId)
PACKAGE_ID_STRING_GETTER(FullName, full_name)
PACKAGE_ID_STRING_GETTER(FamilyName, family_name)
#undef PACKAGE_ID_STRING_GETTER

static HRESULT WINAPI package_id_get_ResourceId( IPackageId *iface, HSTRING *value )
{
    const WCHAR *id = impl_from_IPackageId( iface )->identity->resourceId;
    if (!value) return E_INVALIDARG;
    *value = NULL; /* an empty string: most packages have none */
    return id ? WindowsCreateString( id, wcslen(id), value ) : S_OK;
}

static HRESULT WINAPI package_id_get_Version( IPackageId *iface, PackageVersion *value )
{
    const PACKAGE_VERSION *version = &impl_from_IPackageId( iface )->identity->version;
    if (!value) return E_INVALIDARG;
    value->Major = version->Major;
    value->Minor = version->Minor;
    value->Build = version->Build;
    value->Revision = version->Revision;
    return S_OK;
}

static HRESULT WINAPI package_id_get_Architecture( IPackageId *iface, ProcessorArchitecture *value )
{
    if (!value) return E_INVALIDARG;
    *value = impl_from_IPackageId( iface )->identity->processorArchitecture;
    return S_OK;
}

static const struct IPackageIdVtbl package_id_vtbl =
{
    package_id_QueryInterface,
    package_id_AddRef,
    package_id_Release,
    package_id_GetIids,
    package_id_GetRuntimeClassName,
    package_id_GetTrustLevel,
    package_id_get_Name,
    package_id_get_Version,
    package_id_get_Architecture,
    package_id_get_ResourceId,
    package_id_get_Publisher,
    package_id_get_PublisherId,
    package_id_get_FullName,
    package_id_get_FamilyName,
};

static HRESULT package_id_create( IPackageId **out )
{
    UINT32 id_size = 0, full_size = 0, family_size = 0;
    struct package_id *impl;
    LONG error;

    *out = NULL;
    if ((error = GetCurrentPackageId( &id_size, NULL )) != ERROR_INSUFFICIENT_BUFFER ||
        (error = GetCurrentPackageFullName( &full_size, NULL )) != ERROR_INSUFFICIENT_BUFFER ||
        (error = GetCurrentPackageFamilyName( &family_size, NULL )) != ERROR_INSUFFICIENT_BUFFER)
        return error ? HRESULT_FROM_WIN32( error ) : E_UNEXPECTED;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IPackageId_iface.lpVtbl = &package_id_vtbl;
    impl->ref = 1;
    if (!(impl->identity = calloc( 1, id_size )) || !(impl->full_name = calloc( full_size, sizeof(WCHAR) )) ||
        !(impl->family_name = calloc( family_size, sizeof(WCHAR) )))
        error = ERROR_OUTOFMEMORY;
    else if (!(error = GetCurrentPackageId( &id_size, (BYTE *)impl->identity )) &&
             !(error = GetCurrentPackageFullName( &full_size, impl->full_name )))
        error = GetCurrentPackageFamilyName( &family_size, impl->family_name );
    if (error)
    {
        IPackageId_Release( &impl->IPackageId_iface );
        return HRESULT_FROM_WIN32( error );
    }
    *out = &impl->IPackageId_iface;
    return S_OK;
}

/* Adapted from nexus-wine package_dependencies.h (LGPL-2.1-or-later). */
struct package_dependencies_view
{
    IVectorView_Package IVectorView_iface;
    IIterable_Package IIterable_iface;
    LONG ref;
    UINT32 count;
    IPackage **items;
};

struct package_dependencies_iterator
{
    IIterator_Package IIterator_iface;
    LONG ref;
    struct package_dependencies_view *view;
    UINT32 index;
};

static inline struct package_dependencies_view *impl_from_IVectorView_Package( IVectorView_Package *iface )
{
    return CONTAINING_RECORD( iface, struct package_dependencies_view, IVectorView_iface );
}

static inline struct package_dependencies_view *impl_from_IIterable_Package( IIterable_Package *iface )
{
    return CONTAINING_RECORD( iface, struct package_dependencies_view, IIterable_iface );
}

static inline struct package_dependencies_iterator *impl_from_IIterator_Package( IIterator_Package *iface )
{
    return CONTAINING_RECORD( iface, struct package_dependencies_iterator, IIterator_iface );
}

static ULONG WINAPI view_AddRef( IVectorView_Package *iface );
static ULONG WINAPI view_Release( IVectorView_Package *iface );
static ULONG WINAPI iterator_AddRef( IIterator_Package *iface );
static ULONG WINAPI iterator_Release( IIterator_Package *iface );

static HRESULT WINAPI view_QueryInterface( IVectorView_Package *iface, REFIID iid, void **out )
{
    struct package_dependencies_view *impl = impl_from_IVectorView_Package( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid(iid), out );

    if (!out) return E_POINTER;
    *out = NULL;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IVectorView_Package ))
    {
        *out = &impl->IVectorView_iface;
        view_AddRef( &impl->IVectorView_iface );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IIterable_Package ))
    {
        *out = &impl->IIterable_iface;
        view_AddRef( &impl->IVectorView_iface );
        return S_OK;
    }
    return E_NOINTERFACE;
}

static ULONG WINAPI view_AddRef( IVectorView_Package *iface )
{
    struct package_dependencies_view *impl = impl_from_IVectorView_Package( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI view_Release( IVectorView_Package *iface )
{
    struct package_dependencies_view *impl = impl_from_IVectorView_Package( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    UINT32 i;

    if (!ref)
    {
        for (i = 0; i < impl->count; ++i) IPackage_Release( impl->items[i] );
        free( impl->items );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI view_GetIids( IVectorView_Package *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    if (!count || !iids) return E_INVALIDARG;
    if (!(*iids = CoTaskMemAlloc( 2 * sizeof(**iids) ))) return E_OUTOFMEMORY;
    (*iids)[0] = IID_IVectorView_Package;
    (*iids)[1] = IID_IIterable_Package;
    *count = 2;
    return S_OK;
}

static HRESULT WINAPI view_GetRuntimeClassName( IVectorView_Package *iface, HSTRING *value )
{
    static const WCHAR name[] = L"Windows.Foundation.Collections.IVectorView`1<Windows.ApplicationModel.Package>";
    if (!value) return E_INVALIDARG;
    *value = NULL;
    return WindowsCreateString( name, ARRAY_SIZE(name) - 1, value );
}

static HRESULT WINAPI view_GetTrustLevel( IVectorView_Package *iface, TrustLevel *value )
{
    if (!value) return E_INVALIDARG;
    *value = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI view_GetAt( IVectorView_Package *iface, UINT32 index, IPackage **value )
{
    struct package_dependencies_view *impl = impl_from_IVectorView_Package( iface );

    if (!value) return E_POINTER;
    *value = NULL;
    if (index >= impl->count) return E_BOUNDS;
    IPackage_AddRef( impl->items[index] );
    *value = impl->items[index];
    return S_OK;
}

static HRESULT WINAPI view_get_Size( IVectorView_Package *iface, UINT32 *value )
{
    struct package_dependencies_view *impl = impl_from_IVectorView_Package( iface );

    if (!value) return E_POINTER;
    *value = impl->count;
    return S_OK;
}

static BOOL package_dependency_same( IPackage *left, IPackage *right )
{
    IUnknown *a = NULL, *b = NULL;
    BOOL same = FALSE;

    if (FAILED(IPackage_QueryInterface( left, &IID_IUnknown, (void **)&a ))) return FALSE;
    if (FAILED(IPackage_QueryInterface( right, &IID_IUnknown, (void **)&b )))
    { IUnknown_Release( a ); return FALSE; }
    same = a == b;
    IUnknown_Release( a );
    IUnknown_Release( b );
    return same;
}

static HRESULT WINAPI view_IndexOf( IVectorView_Package *iface, IPackage *element, UINT32 *index, BOOLEAN *value )
{
    struct package_dependencies_view *impl = impl_from_IVectorView_Package( iface );
    UINT32 i;

    if (!index || !value) return E_POINTER;
    *index = 0;
    *value = FALSE;
    if (!element) return S_OK;
    for (i = 0; i < impl->count; ++i)
    {
        if (!package_dependency_same( impl->items[i], element )) continue;
        *index = i;
        *value = TRUE;
        return S_OK;
    }
    return S_OK;
}

static HRESULT WINAPI view_GetMany( IVectorView_Package *iface, UINT32 start_index, UINT32 items_size,
                                    IPackage **items, UINT32 *value )
{
    struct package_dependencies_view *impl = impl_from_IVectorView_Package( iface );
    UINT32 i, count;

    if (!value) return E_POINTER;
    *value = 0;
    if (start_index > impl->count) return E_BOUNDS;
    if (items_size && !items) return E_POINTER;
    count = impl->count - start_index;
    if (count > items_size) count = items_size;
    for (i = 0; i < count; ++i)
    {
        IPackage_AddRef( impl->items[start_index + i] );
        items[i] = impl->items[start_index + i];
    }
    *value = count;
    return S_OK;
}

static const struct IVectorView_PackageVtbl view_vtbl =
{
    view_QueryInterface,
    view_AddRef,
    view_Release,
    view_GetIids,
    view_GetRuntimeClassName,
    view_GetTrustLevel,
    view_GetAt,
    view_get_Size,
    view_IndexOf,
    view_GetMany,
};

static HRESULT WINAPI iterator_QueryInterface( IIterator_Package *iface, REFIID iid, void **out )
{
    struct package_dependencies_iterator *impl = impl_from_IIterator_Package( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid(iid), out );

    if (!out) return E_POINTER;
    *out = NULL;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IIterator_Package ))
    {
        *out = &impl->IIterator_iface;
        iterator_AddRef( &impl->IIterator_iface );
        return S_OK;
    }
    return E_NOINTERFACE;
}

static ULONG WINAPI iterator_AddRef( IIterator_Package *iface )
{
    struct package_dependencies_iterator *impl = impl_from_IIterator_Package( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI iterator_Release( IIterator_Package *iface )
{
    struct package_dependencies_iterator *impl = impl_from_IIterator_Package( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref)
    {
        view_Release( &impl->view->IVectorView_iface );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI iterator_GetIids( IIterator_Package *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    if (!count || !iids) return E_INVALIDARG;
    if (!(*iids = CoTaskMemAlloc( sizeof(**iids) ))) return E_OUTOFMEMORY;
    **iids = IID_IIterator_Package;
    *count = 1;
    return S_OK;
}

static HRESULT WINAPI iterator_GetRuntimeClassName( IIterator_Package *iface, HSTRING *value )
{
    static const WCHAR name[] = L"Windows.Foundation.Collections.IIterator`1<Windows.ApplicationModel.Package>";
    if (!value) return E_INVALIDARG;
    *value = NULL;
    return WindowsCreateString( name, ARRAY_SIZE(name) - 1, value );
}

static HRESULT WINAPI iterator_GetTrustLevel( IIterator_Package *iface, TrustLevel *value )
{
    if (!value) return E_INVALIDARG;
    *value = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI iterator_get_Current( IIterator_Package *iface, IPackage **value )
{
    struct package_dependencies_iterator *impl = impl_from_IIterator_Package( iface );

    if (!value) return E_POINTER;
    *value = NULL;
    if (impl->index >= impl->view->count) return E_BOUNDS;
    IPackage_AddRef( impl->view->items[impl->index] );
    *value = impl->view->items[impl->index];
    return S_OK;
}

static HRESULT WINAPI iterator_get_HasCurrent( IIterator_Package *iface, boolean *value )
{
    struct package_dependencies_iterator *impl = impl_from_IIterator_Package( iface );

    if (!value) return E_POINTER;
    *value = impl->index < impl->view->count;
    return S_OK;
}

static HRESULT WINAPI iterator_MoveNext( IIterator_Package *iface, boolean *value )
{
    struct package_dependencies_iterator *impl = impl_from_IIterator_Package( iface );

    if (!value) return E_POINTER;
    if (impl->index < impl->view->count) ++impl->index;
    *value = impl->index < impl->view->count;
    return S_OK;
}

static HRESULT WINAPI iterator_GetMany( IIterator_Package *iface, UINT32 items_size,
                                        IPackage **items, UINT32 *value )
{
    struct package_dependencies_iterator *impl = impl_from_IIterator_Package( iface );
    UINT32 i, count;

    if (!value) return E_POINTER;
    *value = 0;
    if (items_size && !items) return E_POINTER;
    count = impl->view->count - impl->index;
    if (count > items_size) count = items_size;
    for (i = 0; i < count; ++i)
    {
        IPackage_AddRef( impl->view->items[impl->index + i] );
        items[i] = impl->view->items[impl->index + i];
    }
    impl->index += count;
    *value = count;
    return S_OK;
}

static const struct IIterator_PackageVtbl iterator_vtbl =
{
    iterator_QueryInterface,
    iterator_AddRef,
    iterator_Release,
    iterator_GetIids,
    iterator_GetRuntimeClassName,
    iterator_GetTrustLevel,
    iterator_get_Current,
    iterator_get_HasCurrent,
    iterator_MoveNext,
    iterator_GetMany,
};

static HRESULT WINAPI view_First( IIterable_Package *iface, IIterator_Package **value )
{
    struct package_dependencies_view *impl = impl_from_IIterable_Package( iface );
    struct package_dependencies_iterator *iterator;

    if (!value) return E_POINTER;
    *value = NULL;
    if (!(iterator = calloc( 1, sizeof(*iterator) ))) return E_OUTOFMEMORY;
    iterator->IIterator_iface.lpVtbl = &iterator_vtbl;
    iterator->ref = 1;
    iterator->view = impl;
    view_AddRef( &impl->IVectorView_iface );
    *value = &iterator->IIterator_iface;
    return S_OK;
}

static HRESULT WINAPI iterable_QueryInterface( IIterable_Package *iface, REFIID iid, void **out )
{
    struct package_dependencies_view *impl = impl_from_IIterable_Package( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid(iid), out );

    if (!out) return E_POINTER;
    *out = NULL;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IVectorView_Package ))
    {
        *out = &impl->IVectorView_iface;
        view_AddRef( &impl->IVectorView_iface );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IIterable_Package ))
    {
        *out = &impl->IIterable_iface;
        view_AddRef( &impl->IVectorView_iface );
        return S_OK;
    }
    return E_NOINTERFACE;
}

static ULONG WINAPI iterable_AddRef( IIterable_Package *iface )
{
    return view_AddRef( &impl_from_IIterable_Package( iface )->IVectorView_iface );
}

static ULONG WINAPI iterable_Release( IIterable_Package *iface )
{
    return view_Release( &impl_from_IIterable_Package( iface )->IVectorView_iface );
}

static HRESULT WINAPI iterable_GetIids( IIterable_Package *iface, ULONG *count, IID **iids )
{
    return view_GetIids( &impl_from_IIterable_Package( iface )->IVectorView_iface, count, iids );
}

static HRESULT WINAPI iterable_GetRuntimeClassName( IIterable_Package *iface, HSTRING *value )
{
    return view_GetRuntimeClassName( &impl_from_IIterable_Package( iface )->IVectorView_iface, value );
}

static HRESULT WINAPI iterable_GetTrustLevel( IIterable_Package *iface, TrustLevel *value )
{
    return view_GetTrustLevel( &impl_from_IIterable_Package( iface )->IVectorView_iface, value );
}

static const struct IIterable_PackageVtbl iterable_vtbl =
{
    iterable_QueryInterface,
    iterable_AddRef,
    iterable_Release,
    iterable_GetIids,
    iterable_GetRuntimeClassName,
    iterable_GetTrustLevel,
    view_First,
};

static HRESULT package_dependencies_view_create( IPackage **items, UINT32 count, IVectorView_Package **out )
{
    struct package_dependencies_view *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IVectorView_iface.lpVtbl = &view_vtbl;
    impl->IIterable_iface.lpVtbl = &iterable_vtbl;
    impl->ref = 1;
    impl->count = count;
    impl->items = items;
    *out = &impl->IVectorView_iface;
    return S_OK;
}

struct package
{
    IPackage IPackage_iface;
    IPackage2 IPackage2_iface;
    IPackage4 IPackage4_iface;
    LONG ref;
};

static inline struct package *impl_from_IPackage( IPackage *iface )
{
    return CONTAINING_RECORD( iface, struct package, IPackage_iface );
}

static HRESULT WINAPI package_QueryInterface( IPackage *iface, REFIID iid, void **out )
{
    struct package *impl = impl_from_IPackage( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IPackage ))
    {
        *out = &impl->IPackage_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IPackage2 ))
    {
        *out = &impl->IPackage2_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IPackage4 ))
    {
        *out = &impl->IPackage4_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI package_AddRef( IPackage *iface )
{
    struct package *impl = impl_from_IPackage( iface );
    ULONG ref = InterlockedIncrement( &impl->ref );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI package_Release( IPackage *iface )
{
    struct package *impl = impl_from_IPackage( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );

    if (!ref) free( impl );
    return ref;
}

static HRESULT WINAPI package_GetIids( IPackage *iface, ULONG *iid_count, IID **iids )
{
    FIXME( "iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids );
    return E_NOTIMPL;
}

static HRESULT WINAPI package_GetRuntimeClassName( IPackage *iface, HSTRING *class_name )
{
    FIXME( "iface %p, class_name %p stub!\n", iface, class_name );
    return E_NOTIMPL;
}

static HRESULT WINAPI package_GetTrustLevel( IPackage *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p stub!\n", iface, trust_level );
    return E_NOTIMPL;
}

static HRESULT WINAPI package_get_Id( IPackage *iface, IPackageId **value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_INVALIDARG;
    return package_id_create( value );
}

static HRESULT WINAPI package_get_InstalledLocation( IPackage *iface, IStorageFolder **value )
{
    struct storage_folder *impl;

    TRACE( "iface %p, value %p\n", iface, value );

    if (!value) return E_INVALIDARG;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;

    impl->IStorageFolder_iface.lpVtbl = &storage_folder_vtbl;
    impl->IStorageItem_iface.lpVtbl = &storage_item_vtbl;
    impl->ref = 1;

    *value = &impl->IStorageFolder_iface;
    TRACE( "created IStorageFolder %p.\n", *value );
    return S_OK;
}

static HRESULT WINAPI package_get_IsFramework( IPackage *iface, boolean *value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_INVALIDARG;
    *value = FALSE;
    return S_OK;
}

static HRESULT WINAPI package_get_Dependencies( IPackage *iface, IVectorView_Package **value )
{
    if (!value) return E_INVALIDARG;
    *value = NULL;
    /* kernelbase currently registers only the main package. A manifest
     * MinVersion is not an installed framework identity. */
    TRACE( "returning current empty package graph.\n" );
    return package_dependencies_view_create( NULL, 0, value );
}

static const struct IPackageVtbl package_vtbl =
{
    package_QueryInterface,
    package_AddRef,
    package_Release,
    /* IInspectable methods */
    package_GetIids,
    package_GetRuntimeClassName,
    package_GetTrustLevel,
    /* IPackage methods */
    package_get_Id,
    package_get_InstalledLocation,
    package_get_IsFramework,
    package_get_Dependencies,
};

DEFINE_IINSPECTABLE( package2, IPackage2, struct package, IPackage_iface )
static HRESULT WINAPI package2_get_DisplayName( IPackage2 *iface, HSTRING *value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    return E_NOTIMPL;
}
static HRESULT WINAPI package2_get_PublisherDisplayName( IPackage2 *iface, HSTRING *value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    return E_NOTIMPL;
}
static HRESULT WINAPI package2_get_Description( IPackage2 *iface, HSTRING *value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    return E_NOTIMPL;
}
static HRESULT WINAPI package2_get_Logo( IPackage2 *iface, IUriRuntimeClass * *value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    return E_NOTIMPL;
}
static HRESULT WINAPI package2_get_IsResourcePackage( IPackage2 *iface, boolean *value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_INVALIDARG;
    *value = FALSE;
    return S_OK;
}
static HRESULT WINAPI package2_get_IsBundle( IPackage2 *iface, boolean *value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_INVALIDARG;
    *value = FALSE;
    return S_OK;
}
static HRESULT WINAPI package2_get_IsDevelopmentMode( IPackage2 *iface, boolean *value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_INVALIDARG;
    *value = FALSE;
    return S_OK;
}
static const struct IPackage2Vtbl package2_vtbl =
{
    package2_QueryInterface, package2_AddRef, package2_Release,
    package2_GetIids, package2_GetRuntimeClassName, package2_GetTrustLevel,
    package2_get_DisplayName, package2_get_PublisherDisplayName, package2_get_Description, package2_get_Logo,
    package2_get_IsResourcePackage, package2_get_IsBundle, package2_get_IsDevelopmentMode,
};

DEFINE_IINSPECTABLE( package4, IPackage4, struct package, IPackage_iface )

static HRESULT WINAPI package4_get_SignatureKind( IPackage4 *iface, PackageSignatureKind *value )
{
    if (!value) return E_INVALIDARG;
    TRACE( "iface %p, value %p.\n", iface, value );
    /* The loose manifest registration in kernelbase carries no signature. */
    *value = PackageSignatureKind_None;
    return S_OK;
}

static HRESULT WINAPI package4_get_IsOptional( IPackage4 *iface, boolean *value )
{
    if (!value) return E_INVALIDARG;
    /* only the main package is registered */
    *value = FALSE;
    return S_OK;
}

static HRESULT WINAPI package4_VerifyContentIntegrityAsync( IPackage4 *iface, IAsyncOperation_boolean **operation )
{
    if (!operation) return E_INVALIDARG;
    *operation = NULL;
    /* Metadata authentication is not a verification of the complete payload. */
    return E_NOTIMPL;
}

static const struct IPackage4Vtbl package4_vtbl =
{
    package4_QueryInterface, package4_AddRef, package4_Release,
    package4_GetIids, package4_GetRuntimeClassName, package4_GetTrustLevel,
    package4_get_SignatureKind, package4_get_IsOptional, package4_VerifyContentIntegrityAsync,
};

DEFINE_IINSPECTABLE( package_statics, IPackageStatics, struct package_statics, IActivationFactory_iface )

static HRESULT WINAPI package_statics_get_Current( IPackageStatics *iface, IPackage **value )
{
    struct package *impl;

    TRACE( "iface %p, value %p\n", iface, value );

    if (!value) return E_INVALIDARG;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;

    impl->IPackage_iface.lpVtbl = &package_vtbl;
    impl->IPackage2_iface.lpVtbl = &package2_vtbl;
    impl->IPackage4_iface.lpVtbl = &package4_vtbl;
    impl->ref = 1;

    *value = &impl->IPackage_iface;
    TRACE( "created IPackage %p.\n", *value );
    return S_OK;
}

static const struct IPackageStaticsVtbl package_statics_vtbl =
{
    package_statics_QueryInterface,
    package_statics_AddRef,
    package_statics_Release,
    /* IInspectable methods */
    package_statics_GetIids,
    package_statics_GetRuntimeClassName,
    package_statics_GetTrustLevel,
    /* IPackageStatics methods */
    package_statics_get_Current,
};

static struct package_statics package_statics =
{
    {&factory_vtbl},
    {&package_statics_vtbl},
    1,
};

IActivationFactory *package_factory = &package_statics.IActivationFactory_iface;
