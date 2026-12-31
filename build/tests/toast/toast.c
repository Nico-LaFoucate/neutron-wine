/* Test of the WinRT classes behind toast notifications: Windows.UI.Notifications (wpnapps.dll) and
 * Windows.Data.Xml.Dom (msxml6.dll).
 * Build with build.sh, run with run.sh.
 * toast.exe [mta]: all checks, exit code = number of failures. toast.exe absent: the classes must be refused.
 * toast.exe read|mixed|show|badns|foreign|weak|cycle|zero|present|handler: one test each, see there.
 * toast.exe leak: leaves one object behind per round, the count at the end must FAIL. */
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <stdio.h>
#include <wchar.h>
#include <roapi.h>
#include <weakreference.h>
#include <winstring.h>
#define WIDL_using_Windows_Foundation
#define WIDL_using_Windows_Foundation_Collections
#include <windows.foundation.h>
#define WIDL_using_Windows_Data_Xml_Dom
#include <windows.data.xml.dom.h>
#define WIDL_using_Windows_UI_Notifications
#include <windows.ui.notifications.h>

static int failures, checks;
#define ok( cond, ... ) do { checks++; if (!(cond)) { failures++; printf( "FAIL line %d: ", __LINE__ ); printf( __VA_ARGS__ ); printf( "\n" ); fflush( stdout ); } } while (0)
#define ok_hr( hr, want ) do { HRESULT h_ = (hr); ok( h_ == (HRESULT)(want), "%s: got %#lx, want %#lx", #hr, (long)h_, (long)(want) ); } while (0)

#define NOT_FOUND HRESULT_FROM_WIN32( ERROR_NOT_FOUND )
#define DISABLED 0x803E0111

static HSTRING hs( const WCHAR *str ) { HSTRING ret; WindowsCreateString( str, wcslen( str ), &ret ); return ret; }
static BOOL hs_is( HSTRING str, const WCHAR *want )
{
    BOOL ret = !wcscmp( WindowsGetStringRawBuffer( str, NULL ), want );
    if (!ret) printf( "  have \"%ls\"\n  want \"%ls\"\n", WindowsGetStringRawBuffer( str, NULL ), want );
    WindowsDeleteString( str );
    return ret;
}

/* ---- an event handler; one vtable serves every TypedEventHandler ---- */
struct handler
{
    ITypedEventHandler_ToastNotification_ToastFailedEventArgs iface;
    LONG ref, calls;
    HRESULT error;
    DWORD tid;
    void *sender;
    HANDLE event;
};
static HRESULT WINAPI h_qi( ITypedEventHandler_ToastNotification_ToastFailedEventArgs *iface, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_ITypedEventHandler_ToastNotification_ToastFailedEventArgs ))
    {
        *out = iface;
        InterlockedIncrement( &((struct handler *)iface)->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI h_addref( ITypedEventHandler_ToastNotification_ToastFailedEventArgs *iface ) { return InterlockedIncrement( &((struct handler *)iface)->ref ); }
static ULONG WINAPI h_release( ITypedEventHandler_ToastNotification_ToastFailedEventArgs *iface ) { return InterlockedDecrement( &((struct handler *)iface)->ref ); }
static HRESULT WINAPI h_invoke( ITypedEventHandler_ToastNotification_ToastFailedEventArgs *iface, IToastNotification *sender, IToastFailedEventArgs *args )
{
    struct handler *h = (struct handler *)iface;
    IToastFailedEventArgs_get_ErrorCode( args, &h->error );
    h->tid = GetCurrentThreadId();
    h->sender = sender;
    InterlockedIncrement( &h->calls );
    SetEvent( h->event );
    return S_OK;
}
static ITypedEventHandler_ToastNotification_ToastFailedEventArgsVtbl h_vtbl = { h_qi, h_addref, h_release, h_invoke };
static void handler_init( struct handler *h )
{
    memset( h, 0, sizeof(*h) );
    h->iface.lpVtbl = &h_vtbl;
    h->ref = 1;
    h->event = CreateEventW( NULL, FALSE, FALSE, NULL );
}

static HRESULT get_factory( const WCHAR *name, REFIID iid, void **out )
{
    HSTRING str = hs( name );
    HRESULT hr;
    *out = NULL;
    hr = RoGetActivationFactory( str, iid, out );
    WindowsDeleteString( str );
    return hr;
}

#define MANAGER L"Windows.UI.Notifications.ToastNotificationManager"
#define TOAST L"Windows.UI.Notifications.ToastNotification"
#define XMLDOC L"Windows.Data.Xml.Dom.XmlDocument"
#define SETTINGS L"Windows.Data.Xml.Dom.XmlLoadSettings"

static IToastNotificationManagerStatics *statics;
static IToastNotificationManagerStatics2 *statics2;
static IToastNotificationFactory *toasts;
static HSTRING app;

/* the rules of COM for one object: same IUnknown from everywhere, GetIids tells the truth, class name */
static void check_object( void *object, const WCHAR *name, BOOL agile )
{
    IInspectable *insp, *other;
    IUnknown *unk, *unk2;
    HSTRING str = NULL;
    TrustLevel level = 7;
    ULONG i, count = 0, before, after;
    IID *iids = NULL;
    HRESULT hr;

    hr = IUnknown_QueryInterface( (IUnknown *)object, &IID_IInspectable, (void **)&insp );
    ok( hr == S_OK, "%ls: no IInspectable %#lx", name, (long)hr );
    if (hr) return;
    IUnknown_QueryInterface( (IUnknown *)object, &IID_IUnknown, (void **)&unk );
    before = IUnknown_AddRef( unk ); IUnknown_Release( unk );
    ok_hr( IInspectable_GetRuntimeClassName( insp, &str ), S_OK );
    ok( hs_is( str, name ), "class name" );
    ok_hr( IInspectable_GetTrustLevel( insp, &level ), S_OK );
    ok( level == BaseTrust, "trust level %d", level );
    ok_hr( IInspectable_GetIids( insp, &count, &iids ), S_OK );
    ok( count > 0, "no iids" );
    for (i = 0; i < count; i++)
    {
        hr = IInspectable_QueryInterface( insp, &iids[i], (void **)&other );
        ok( hr == S_OK, "%ls: iid %lu refused", name, i );
        if (hr) continue;
        IInspectable_QueryInterface( other, &IID_IUnknown, (void **)&unk2 );
        ok( unk == unk2, "%ls: iid %lu has another identity", name, i );
        IUnknown_Release( unk2 );
        str = NULL;
        ok_hr( IInspectable_GetRuntimeClassName( other, &str ), S_OK );
        WindowsDeleteString( str );
        IInspectable_Release( other );
    }
    CoTaskMemFree( iids );
    hr = IInspectable_QueryInterface( insp, &IID_IAgileObject, (void **)&other );
    ok( (hr == S_OK) == agile, "%ls: agile %#lx", name, (long)hr );
    if (!hr) IInspectable_Release( other );
    hr = IInspectable_QueryInterface( insp, &IID_IMarshal, (void **)&other );
    ok( hr == S_OK, "%ls: IMarshal %#lx", name, (long)hr );
    if (!hr)
    {
        IInspectable_QueryInterface( other, &IID_IUnknown, (void **)&unk2 );
        ok( unk == unk2, "%ls: IMarshal has another identity", name );
        IUnknown_Release( unk2 );
        IInspectable_Release( other );
    }
    other = (void *)1;
    ok_hr( IInspectable_QueryInterface( insp, &IID_IClassFactory, (void **)&other ), E_NOINTERFACE );
    ok( !other, "out not cleared" );
    after = IUnknown_AddRef( unk ); IUnknown_Release( unk );
    ok( before == after, "%ls: %lu references before, %lu after", name, before, after );
    IUnknown_Release( unk );
    IInspectable_Release( insp );
}

static IXmlDocument *load( const WCHAR *xml, HRESULT want )
{
    IInspectable *insp = NULL;
    IXmlDocumentIO *io = NULL;
    IXmlDocument *doc = NULL;
    HSTRING str = hs( XMLDOC );

    ok_hr( RoActivateInstance( str, &insp ), S_OK );
    WindowsDeleteString( str );
    if (!insp) return NULL;
    ok_hr( IInspectable_QueryInterface( insp, &IID_IXmlDocument, (void **)&doc ), S_OK );
    ok_hr( IInspectable_QueryInterface( insp, &IID_IXmlDocumentIO, (void **)&io ), S_OK );
    IInspectable_Release( insp );
    str = hs( xml );
    if (want == S_OK) ok_hr( IXmlDocumentIO_LoadXml( io, str ), S_OK );
    else
    {
        HRESULT hr = IXmlDocumentIO_LoadXml( io, str );
        ok( FAILED(hr), "bad document accepted: %#lx", (long)hr );
    }
    WindowsDeleteString( str );
    IXmlDocumentIO_Release( io );
    return doc;
}

/* Windows' MSXML writes an empty element the way it was read, Wine's as <a/>; both are right */
static HSTRING short_empty( HSTRING str )
{
    WCHAR *buf = _wcsdup( WindowsGetStringRawBuffer( str, NULL ) ), *p, *end;
    HSTRING ret;

    for (p = buf; (p = wcsstr( p, L"></" )); )
    {
        for (end = p; end > buf && *end != '<' && !(end > buf && end[-1] == '>'); end--) ;
        if (*end != '<' || end[1] == '/' || (p > buf && p[-1] == '/') || !(end = wcschr( p + 3, '>' ))) { p++; continue; }
        *p++ = '/';
        memmove( p, end, (wcslen( end ) + 1) * sizeof(WCHAR) );
    }
    ret = hs( buf );
    free( buf );
    WindowsDeleteString( str );
    return ret;
}

static BOOL xml_is( void *node, const WCHAR *want )
{
    IXmlNodeSerializer *ser;
    HSTRING str = NULL;
    IUnknown_QueryInterface( (IUnknown *)node, &IID_IXmlNodeSerializer, (void **)&ser );
    ok_hr( IXmlNodeSerializer_GetXml( ser, &str ), S_OK );
    IXmlNodeSerializer_Release( ser );
    return hs_is( short_empty( str ), want );
}

static const WCHAR simple[] = L"<toast><visual><binding template=\"ToastGeneric\"><text>Hello</text></binding></visual></toast>";

static void test_xml(void)
{
    static const WCHAR src[] = L"<a x=\"1\" y=\"2\"><b>one</b><b>two</b><!--c--><![CDATA[<d>]]></a>";
    IXmlDocument *doc = load( src, S_OK ), *owner;
    IXmlElement *root, *el;
    IXmlNodeList *list;
    IXmlNamedNodeMap *map;
    IVectorView_IXmlNode *view;
    IIterable_IXmlNode *iterable;
    IIterator_IXmlNode *it;
    IXmlNode *node, *node2, *rootnode, *items[8];
    IXmlNodeSelector *sel;
    IXmlNodeSerializer *ser;
    IXmlText *text;
    IXmlAttribute *attr;
    IXmlComment *comment;
    IXmlCDataSection *cdata;
    IXmlCharacterData *chars;
    IInspectable *insp;
    HSTRING s, s2;
    UINT32 n;
    boolean b;
    NodeType type;
    int i;

    if (!doc) return;
    check_object( doc, XMLDOC, TRUE );
    ok( xml_is( doc, src ), "document round trip" );
    ok_hr( IXmlDocument_get_DocumentElement( doc, &root ), S_OK );
    check_object( root, L"Windows.Data.Xml.Dom.XmlElement", TRUE );
    s = NULL; ok_hr( IXmlElement_get_TagName( root, &s ), S_OK ); ok( hs_is( s, L"a" ), "tag" );
    s = hs( L"x" ); s2 = NULL; ok_hr( IXmlElement_GetAttribute( root, s, &s2 ), S_OK ); ok( hs_is( s2, L"1" ), "x" ); WindowsDeleteString( s );
    s = hs( L"nope" ); s2 = NULL; ok_hr( IXmlElement_GetAttribute( root, s, &s2 ), S_OK ); ok( s2 == NULL, "missing attribute" );
    attr = (void *)1; ok_hr( IXmlElement_GetAttributeNode( root, s, &attr ), S_OK ); ok( !attr, "missing attribute node" );
    ok_hr( IXmlElement_RemoveAttribute( root, s ), S_OK ); WindowsDeleteString( s );
    s = hs( L"y" ); s2 = hs( L"3 & 4" ); ok_hr( IXmlElement_SetAttribute( root, s, s2 ), S_OK ); WindowsDeleteString( s2 );
    ok_hr( IXmlElement_GetAttributeNode( root, s, &attr ), S_OK ); WindowsDeleteString( s );
    if (attr)
    {
        check_object( attr, L"Windows.Data.Xml.Dom.XmlAttribute", TRUE );
        s = NULL; ok_hr( IXmlAttribute_get_Value( attr, &s ), S_OK ); ok( hs_is( s, L"3 & 4" ), "value" );
        s = NULL; ok_hr( IXmlAttribute_get_Name( attr, &s ), S_OK ); ok( hs_is( s, L"y" ), "name" );
        IXmlAttribute_Release( attr );
    }
    IXmlElement_QueryInterface( root, &IID_IXmlNode, (void **)&rootnode );
    ok_hr( IXmlNode_get_NodeType( rootnode, &type ), S_OK ); ok( type == NodeType_ElementNode, "type %d", type );
    ok_hr( IXmlNode_get_NodeValue( rootnode, &insp ), S_OK ); ok( !insp, "an element has no value" );
    ok_hr( IXmlNode_HasChildNodes( rootnode, &b ), S_OK ); ok( b, "children" );
    ok_hr( IXmlNode_get_OwnerDocument( rootnode, &owner ), S_OK ); ok( !!owner, "owner" ); if (owner) IXmlDocument_Release( owner );
    ok_hr( IXmlNode_get_NextSibling( rootnode, &node ), S_OK ); ok( !node, "no sibling" );

    ok_hr( IXmlNode_get_Attributes( rootnode, &map ), S_OK );
    check_object( map, L"Windows.Data.Xml.Dom.XmlNamedNodeMap", TRUE );
    ok_hr( IXmlNamedNodeMap_get_Length( map, &n ), S_OK ); ok( n == 2, "%u attributes", n );
    s = hs( L"x" ); ok_hr( IXmlNamedNodeMap_GetNamedItem( map, s, &node ), S_OK ); ok( !!node, "x" ); if (node) IXmlNode_Release( node );
    ok_hr( IXmlNamedNodeMap_RemoveNamedItem( map, s, &node ), S_OK ); ok( !!node, "x" ); if (node) IXmlNode_Release( node );
    ok_hr( IXmlNamedNodeMap_GetNamedItem( map, s, &node ), S_OK ); ok( !node, "x is gone" ); WindowsDeleteString( s );
    IXmlNamedNodeMap_Release( map );

    /* list, view, iterator */
    ok_hr( IXmlNode_get_ChildNodes( rootnode, &list ), S_OK );
    check_object( list, L"Windows.Data.Xml.Dom.XmlNodeList", TRUE );
    ok_hr( IXmlNodeList_get_Length( list, &n ), S_OK ); ok( n == 4, "%u children", n );
    node = (void *)1; ok_hr( IXmlNodeList_Item( list, 4, &node ), S_OK ); ok( !node, "past the end" );
    ok_hr( IXmlNodeList_Item( list, 2, &node ), S_OK );
    ok_hr( IXmlNode_QueryInterface( node, &IID_IXmlComment, (void **)&comment ), S_OK );
    check_object( comment, L"Windows.Data.Xml.Dom.XmlComment", TRUE );
    ok_hr( IXmlComment_QueryInterface( comment, &IID_IXmlCharacterData, (void **)&chars ), S_OK );
    s = hs( L"dd" ); ok_hr( IXmlCharacterData_AppendData( chars, s ), S_OK ); WindowsDeleteString( s );
    ok_hr( IXmlCharacterData_get_Length( chars, &n ), S_OK ); ok( n == 3, "length %u", n );
    s = NULL; ok_hr( IXmlCharacterData_SubstringData( chars, 0, 2, &s ), S_OK ); ok( hs_is( s, L"cd" ), "substring" );
    ok_hr( IXmlCharacterData_DeleteData( chars, 0, 1 ), S_OK );
    s = NULL; ok_hr( IXmlCharacterData_get_Data( chars, &s ), S_OK ); ok( hs_is( s, L"dd" ), "data" );
    IXmlCharacterData_Release( chars ); IXmlComment_Release( comment ); IXmlNode_Release( node );
    ok_hr( IXmlNodeList_Item( list, 3, &node ), S_OK );
    ok_hr( IXmlNode_QueryInterface( node, &IID_IXmlCDataSection, (void **)&cdata ), S_OK );
    check_object( cdata, L"Windows.Data.Xml.Dom.XmlCDataSection", TRUE );
    IXmlCDataSection_Release( cdata ); IXmlNode_Release( node );
    IXmlNodeList_QueryInterface( list, &IID_IVectorView_IXmlNode, (void **)&view );
    ok_hr( IVectorView_IXmlNode_GetAt( view, 4, &node ), E_BOUNDS );
    memset( items, 0, sizeof(items) );
    ok_hr( IVectorView_IXmlNode_GetMany( view, 1, 8, items, &n ), S_OK ); ok( n == 3, "%u items", n );
    for (i = 0; i < 8; i++) if (items[i]) IXmlNode_Release( items[i] );
    ok_hr( IVectorView_IXmlNode_GetMany( view, 5, 8, items, &n ), E_BOUNDS );
    IVectorView_IXmlNode_Release( view );
    IXmlNodeList_QueryInterface( list, &IID_IIterable_IXmlNode, (void **)&iterable );
    ok_hr( IIterable_IXmlNode_First( iterable, &it ), S_OK );
    IIterable_IXmlNode_Release( iterable );
    IXmlNodeList_Release( list ); /* the iterator holds the list */
    for (i = 0, IIterator_IXmlNode_get_HasCurrent( it, &b ); b && i < 10; i++, IIterator_IXmlNode_MoveNext( it, &b ))
    {
        ok_hr( IIterator_IXmlNode_get_Current( it, &node ), S_OK );
        IXmlNode_Release( node );
    }
    ok( i == 4, "%d rounds", i );
    ok_hr( IIterator_IXmlNode_get_Current( it, &node ), E_BOUNDS );
    IIterator_IXmlNode_Release( it );

    /* select and change */
    IXmlDocument_QueryInterface( doc, &IID_IXmlNodeSelector, (void **)&sel );
    s = hs( L"/a/b[2]" ); ok_hr( IXmlNodeSelector_SelectSingleNode( sel, s, &node ), S_OK ); WindowsDeleteString( s );
    ok( !!node, "b[2]" );
    IXmlNode_QueryInterface( node, &IID_IXmlNodeSerializer, (void **)&ser );
    s = NULL; ok_hr( IXmlNodeSerializer_get_InnerText( ser, &s ), S_OK ); ok( hs_is( s, L"two" ), "text" );
    s = hs( L"3 < 4" ); ok_hr( IXmlNodeSerializer_put_InnerText( ser, s ), S_OK ); WindowsDeleteString( s );
    IXmlNodeSerializer_Release( ser );
    ok( xml_is( node, L"<b>3 &lt; 4</b>" ), "b" );
    ok_hr( IXmlNode_RemoveChild( rootnode, node, &node2 ), S_OK ); ok( node2 == node, "the same object" ); IXmlNode_Release( node2 );
    ok_hr( IXmlNode_get_FirstChild( rootnode, &node2 ), S_OK );
    { IXmlNode *r; ok_hr( IXmlNode_InsertBefore( rootnode, node, node2, &r ), S_OK ); if (r) IXmlNode_Release( r ); }
    IXmlNode_Release( node2 ); IXmlNode_Release( node );
    s = hs( L"//nothing" ); ok_hr( IXmlNodeSelector_SelectSingleNode( sel, s, &node ), S_OK ); ok( !node, "nothing" );
    ok_hr( IXmlNodeSelector_SelectNodes( sel, s, &list ), S_OK ); WindowsDeleteString( s );
    ok_hr( IXmlNodeList_get_Length( list, &n ), S_OK ); ok( !n, "%u", n ); IXmlNodeList_Release( list );
    s = hs( L"][" ); ok( FAILED(IXmlNodeSelector_SelectSingleNode( sel, s, &node )), "bad XPath" ); WindowsDeleteString( s );
    IXmlNodeSelector_Release( sel );
    s = hs( L"e" ); ok_hr( IXmlDocument_CreateElement( doc, s, &el ), S_OK ); WindowsDeleteString( s );
    s = hs( L"t<" ); ok_hr( IXmlDocument_CreateTextNode( doc, s, &text ), S_OK ); WindowsDeleteString( s );
    check_object( text, L"Windows.Data.Xml.Dom.XmlText", TRUE );
    { IXmlNode *en, *tn, *r;
      IXmlElement_QueryInterface( el, &IID_IXmlNode, (void **)&en ); IXmlText_QueryInterface( text, &IID_IXmlNode, (void **)&tn );
      ok_hr( IXmlNode_get_NodeValue( tn, &insp ), S_OK ); ok( !!insp, "text has a value" );
      ok_hr( IXmlNode_put_NodeValue( tn, insp ), S_OK ); if (insp) IInspectable_Release( insp );
      ok_hr( IXmlNode_AppendChild( en, tn, &r ), S_OK ); IXmlNode_Release( r );
      ok_hr( IXmlNode_AppendChild( rootnode, en, &r ), S_OK ); IXmlNode_Release( r );
      ok_hr( IXmlNode_AppendChild( en, NULL, &r ), E_INVALIDARG );
      ok_hr( IXmlNode_AppendChild( en, tn, NULL ), E_POINTER );
      IXmlNode_Release( en ); IXmlNode_Release( tn ); }
    IXmlText_Release( text ); IXmlElement_Release( el );
    ok( xml_is( doc, L"<a y=\"3 &amp; 4\"><b>3 &lt; 4</b><b>one</b><!--dd--><![CDATA[<d>]]><e>t&lt;</e></a>" ), "changed document" );
    IXmlNode_Release( rootnode );

    /* a node keeps its document alive */
    ok( IXmlDocument_Release( doc ) == 0, "document reference left" );
    ok( xml_is( root, L"<a y=\"3 &amp; 4\"><b>3 &lt; 4</b><b>one</b><!--dd--><![CDATA[<d>]]><e>t&lt;</e></a>" ), "after the document" );
    ok( IXmlElement_Release( root ) == 0, "element reference left" );

    /* documents that do not parse */
    if ((doc = load( L"<a><b></a>", E_FAIL ))) IXmlDocument_Release( doc );
    if ((doc = load( L"", E_FAIL ))) IXmlDocument_Release( doc );
    if ((doc = load( L"<!DOCTYPE a [<!ELEMENT a ANY>]><a/>", E_FAIL ))) IXmlDocument_Release( doc );
    ok_hr( get_factory( SETTINGS, &IID_IActivationFactory, (void **)&insp ), S_OK );
    if (insp)
    {
        IXmlLoadSettings *set; IXmlDocumentIO *io;
        ok_hr( IActivationFactory_ActivateInstance( (IActivationFactory *)insp, (IInspectable **)&set ), S_OK );
        IInspectable_Release( insp );
        insp = (IInspectable *)set; IInspectable_QueryInterface( insp, &IID_IXmlLoadSettings, (void **)&set ); IInspectable_Release( insp );
        ok_hr( IXmlLoadSettings_get_ProhibitDtd( set, &b ), S_OK ); ok( b, "ProhibitDtd default" );
        ok_hr( IXmlLoadSettings_put_ProhibitDtd( set, FALSE ), S_OK );
        doc = load( simple, S_OK );
        IXmlDocument_QueryInterface( doc, &IID_IXmlDocumentIO, (void **)&io );
        s = hs( L"<!DOCTYPE a [<!ELEMENT a ANY>]><a/>" );
        ok_hr( IXmlDocumentIO_LoadXmlWithSettings( io, s, set ), S_OK );
        ok_hr( IXmlDocumentIO_LoadXmlWithSettings( io, s, NULL ), E_INVALIDARG );
        WindowsDeleteString( s );
        IXmlDocumentIO_Release( io ); IXmlDocument_Release( doc );
        ok( IXmlLoadSettings_Release( set ) == 0, "settings left" );
    }
}

static void test_templates(void)
{
    static const struct { int type; const WCHAR *xml; } t[] =
    {
        { 0, L"<toast><visual><binding template=\"ToastImageAndText01\"><image id=\"1\" src=\"\"/><text id=\"1\">Hi</text></binding></visual></toast>" },
        { 3, L"<toast><visual><binding template=\"ToastImageAndText04\"><image id=\"1\" src=\"\"/><text id=\"1\">Hi</text><text id=\"2\"/><text id=\"3\"/></binding></visual></toast>" },
        { 4, L"<toast><visual><binding template=\"ToastText01\"><text id=\"1\">Hi</text></binding></visual></toast>" },
        { 5, L"<toast><visual><binding template=\"ToastText02\"><text id=\"1\">Hi</text><text id=\"2\"/></binding></visual></toast>" },
    };
    static const UINT texts[] = { 1, 2, 2, 3, 1, 2, 2, 3 };
    IXmlDocument *doc;
    IXmlNodeList *list;
    IXmlNode *node, *tn, *r;
    IXmlText *text;
    HSTRING s;
    UINT32 n;
    int i, j;

    for (i = 0; i < 8; i++)
    {
        ok_hr( IToastNotificationManagerStatics_GetTemplateContent( statics, i, &doc ), S_OK );
        if (!doc) continue;
        s = hs( L"text" ); ok_hr( IXmlDocument_GetElementsByTagName( doc, s, &list ), S_OK ); WindowsDeleteString( s );
        ok_hr( IXmlNodeList_get_Length( list, &n ), S_OK ); ok( n == texts[i], "template %d: %u texts", i, n );
        /* as in Microsoft's sample */
        ok_hr( IXmlNodeList_Item( list, 0, &node ), S_OK );
        s = hs( L"Hi" ); ok_hr( IXmlDocument_CreateTextNode( doc, s, &text ), S_OK ); WindowsDeleteString( s );
        IXmlText_QueryInterface( text, &IID_IXmlNode, (void **)&tn );
        ok_hr( IXmlNode_AppendChild( node, tn, &r ), S_OK );
        IXmlNode_Release( r ); IXmlNode_Release( tn ); IXmlText_Release( text ); IXmlNode_Release( node ); IXmlNodeList_Release( list );
        for (j = 0; j < ARRAYSIZE(t); j++) if (t[j].type == i) ok( xml_is( doc, t[j].xml ), "template %d", i );
        ok( IXmlDocument_Release( doc ) == 0, "template document left" );
    }
    doc = (void *)1;
    ok_hr( IToastNotificationManagerStatics_GetTemplateContent( statics, 8, &doc ), E_INVALIDARG ); ok( !doc, "out" );
    ok_hr( IToastNotificationManagerStatics_GetTemplateContent( statics, -1, &doc ), E_INVALIDARG );
    ok_hr( IToastNotificationManagerStatics_GetTemplateContent( statics, 0, NULL ), E_POINTER );
}

static void test_manager(void)
{
    IToastNotificationManagerStatics5 *statics5;
    IToastNotificationManagerForUser *user;
    IToastNotifier2 *notifier2;
    IVectorView_ScheduledToastNotification *sched;
    IVectorView_ToastNotification *hist;
    IToastNotificationHistory *history;
    IToastNotificationHistory2 *history2;
    IToastNotifier *notifier;
    IActivationFactory *factory;
    IInspectable *insp;
    NotificationSetting setting;
    HSTRING s;
    UINT32 n;

    check_object( statics, MANAGER, TRUE );
    check_object( toasts, TOAST, TRUE );
    IToastNotificationManagerStatics_QueryInterface( statics, &IID_IActivationFactory, (void **)&factory );
    insp = (void *)1; ok_hr( IActivationFactory_ActivateInstance( factory, &insp ), E_NOTIMPL ); ok( !insp, "out" );
    IActivationFactory_Release( factory );

    notifier = (void *)1;
    ok_hr( IToastNotificationManagerStatics_CreateToastNotifier( statics, &notifier ), NOT_FOUND ); ok( !notifier, "out" );
    ok_hr( IToastNotificationManagerStatics_CreateToastNotifier( statics, NULL ), E_POINTER );
    ok_hr( IToastNotificationManagerStatics_CreateToastNotifierWithId( statics, app, NULL ), E_POINTER );
    notifier = (void *)1;
    ok_hr( IToastNotificationManagerStatics_CreateToastNotifierWithId( statics, NULL, &notifier ), E_INVALIDARG ); ok( !notifier, "out" );
    ok_hr( IToastNotificationManagerStatics_CreateToastNotifierWithId( statics, app, &notifier ), S_OK );
    check_object( notifier, L"Windows.UI.Notifications.ToastNotifier", TRUE );
    setting = 9; ok_hr( IToastNotifier_get_Setting( notifier, &setting ), S_OK ); ok( setting == NotificationSetting_DisabledForUser, "setting %d", setting );
    ok_hr( IToastNotifier_get_Setting( notifier, NULL ), E_POINTER );
    ok_hr( IToastNotifier_Show( notifier, NULL ), E_INVALIDARG );
    ok_hr( IToastNotifier_Hide( notifier, NULL ), E_INVALIDARG );
    ok_hr( IToastNotifier_AddToSchedule( notifier, NULL ), E_INVALIDARG );
    ok_hr( IToastNotifier_AddToSchedule( notifier, (IScheduledToastNotification *)notifier ), DISABLED );
    ok_hr( IToastNotifier_RemoveFromSchedule( notifier, NULL ), E_INVALIDARG );
    ok_hr( IToastNotifier_RemoveFromSchedule( notifier, (IScheduledToastNotification *)notifier ), NOT_FOUND );
    ok_hr( IToastNotifier_GetScheduledToastNotifications( notifier, NULL ), E_POINTER );
    ok_hr( IToastNotifier_GetScheduledToastNotifications( notifier, &sched ), S_OK );
    check_object( sched, L"Windows.Foundation.Collections.IVectorView`1<Windows.UI.Notifications.ScheduledToastNotification>", TRUE );
    n = 7; ok_hr( IVectorView_ScheduledToastNotification_get_Size( sched, &n ), S_OK ); ok( !n, "%u", n );
    { IScheduledToastNotification *x = (void *)1; ok_hr( IVectorView_ScheduledToastNotification_GetAt( sched, 0, &x ), E_BOUNDS ); ok( !x, "out" ); }
    IVectorView_ScheduledToastNotification_Release( sched );
    ok_hr( IToastNotifier_QueryInterface( notifier, &IID_IToastNotifier2, (void **)&notifier2 ), S_OK );
    { NotificationUpdateResult r; ok_hr( IToastNotifier2_UpdateWithTag( notifier2, NULL, app, &r ), E_INVALIDARG ); }
    IToastNotifier2_Release( notifier2 );
    ok( IToastNotifier_Release( notifier ) == 0, "notifier left" );

    ok_hr( IToastNotificationManagerStatics2_get_History( statics2, NULL ), E_POINTER );
    ok_hr( IToastNotificationManagerStatics2_get_History( statics2, &history ), S_OK );
    check_object( history, L"Windows.UI.Notifications.ToastNotificationHistory", TRUE );
    ok_hr( IToastNotificationHistory_Clear( history ), NOT_FOUND );
    ok_hr( IToastNotificationHistory_ClearWithId( history, app ), S_OK );
    ok_hr( IToastNotificationHistory_ClearWithId( history, NULL ), E_INVALIDARG );
    s = hs( L"tag" );
    ok_hr( IToastNotificationHistory_Remove( history, s ), NOT_FOUND );
    ok_hr( IToastNotificationHistory_Remove( history, NULL ), E_INVALIDARG );
    ok_hr( IToastNotificationHistory_RemoveGroup( history, s ), NOT_FOUND );
    ok_hr( IToastNotificationHistory_RemoveGroupedTag( history, s, s ), NOT_FOUND );
    ok_hr( IToastNotificationHistory_RemoveGroupWithId( history, s, app ), S_OK );
    ok_hr( IToastNotificationHistory_RemoveGroupedTagWithId( history, s, s, app ), S_OK );
    WindowsDeleteString( s );
    ok_hr( IToastNotificationHistory_QueryInterface( history, &IID_IToastNotificationHistory2, (void **)&history2 ), S_OK );
    ok_hr( IToastNotificationHistory2_GetHistory( history2, &hist ), NOT_FOUND );
    ok_hr( IToastNotificationHistory2_GetHistoryWithId( history2, app, &hist ), S_OK );
    n = 7; ok_hr( IVectorView_ToastNotification_get_Size( hist, &n ), S_OK ); ok( !n, "%u", n );
    IVectorView_ToastNotification_Release( hist );
    IToastNotificationHistory2_Release( history2 );
    ok( IToastNotificationHistory_Release( history ) == 0, "history left" );

    ok_hr( IToastNotificationManagerStatics_QueryInterface( statics, &IID_IToastNotificationManagerStatics5, (void **)&statics5 ), S_OK );
    ok_hr( IToastNotificationManagerStatics5_GetDefault( statics5, &user ), S_OK );
    check_object( user, L"Windows.UI.Notifications.ToastNotificationManagerForUser", TRUE );
    ok_hr( IToastNotificationManagerForUser_CreateToastNotifierWithId( user, app, &notifier ), S_OK );
    IToastNotifier_Release( notifier );
    ok( IToastNotificationManagerForUser_Release( user ) == 0, "user left" );
    IToastNotificationManagerStatics5_Release( statics5 );
}

static void test_toast(void)
{
    IXmlDocument *doc = load( simple, S_OK ), *doc2;
    IToastNotification2 *toast2;
    IToastNotification3 *toast3;
    IToastNotification4 *toast4;
    IToastNotification6 *toast6;
    IToastNotification *toast;
    IToastNotifier *notifier;
    IReference_DateTime *exp;
    INotificationData *data;
    EventRegistrationToken token[4], bad;
    ToastNotificationPriority prio;
    NotificationMirroring mirror;
    struct handler h, h2, other;
    WCHAR longtag[66];
    HSTRING s;
    boolean b;

    handler_init( &h ); handler_init( &h2 ); handler_init( &other );
    toast = (void *)1;
    ok_hr( IToastNotificationFactory_CreateToastNotification( toasts, NULL, &toast ), E_INVALIDARG ); ok( !toast, "out" );
    ok_hr( IToastNotificationFactory_CreateToastNotification( toasts, doc, NULL ), E_POINTER );
    ok_hr( IToastNotificationFactory_CreateToastNotification( toasts, doc, &toast ), S_OK );
    check_object( toast, TOAST, TRUE );
    ok_hr( IToastNotification_get_Content( toast, &doc2 ), S_OK ); ok( doc == doc2, "the same document" ); IXmlDocument_Release( doc2 );
    ok_hr( IToastNotification_get_Content( toast, NULL ), E_POINTER );
    exp = (void *)1; ok_hr( IToastNotification_get_ExpirationTime( toast, &exp ), S_OK ); ok( !exp, "no expiration" );
    ok_hr( IToastNotification_put_ExpirationTime( toast, NULL ), S_OK );
    IToastNotification_QueryInterface( toast, &IID_IToastNotification2, (void **)&toast2 );
    s = (void *)1; ok_hr( IToastNotification2_get_Tag( toast2, &s ), S_OK ); ok( !s, "no tag" );
    s = hs( L"T" ); ok_hr( IToastNotification2_put_Tag( toast2, s ), S_OK ); WindowsDeleteString( s );
    s = NULL; ok_hr( IToastNotification2_get_Tag( toast2, &s ), S_OK ); ok( hs_is( s, L"T" ), "tag" );
    s = hs( L"G" ); ok_hr( IToastNotification2_put_Group( toast2, s ), S_OK ); WindowsDeleteString( s );
    s = NULL; ok_hr( IToastNotification2_get_Group( toast2, &s ), S_OK ); ok( hs_is( s, L"G" ), "group" );
    wmemset( longtag, 'a', 65 ); longtag[65] = 0;
    s = hs( longtag ); ok_hr( IToastNotification2_put_Tag( toast2, s ), E_INVALIDARG ); WindowsDeleteString( s );
    ok_hr( IToastNotification2_put_SuppressPopup( toast2, TRUE ), S_OK );
    ok_hr( IToastNotification2_get_SuppressPopup( toast2, &b ), S_OK ); ok( b, "suppress" );
    IToastNotification2_Release( toast2 );
    IToastNotification_QueryInterface( toast, &IID_IToastNotification3, (void **)&toast3 );
    ok_hr( IToastNotification3_get_NotificationMirroring( toast3, &mirror ), S_OK ); ok( !mirror, "mirroring" );
    ok_hr( IToastNotification3_put_NotificationMirroring( toast3, 5 ), E_INVALIDARG );
    s = NULL; ok_hr( IToastNotification3_get_RemoteId( toast3, &s ), S_OK ); ok( !s, "remote id" );
    IToastNotification3_Release( toast3 );
    IToastNotification_QueryInterface( toast, &IID_IToastNotification4, (void **)&toast4 );
    ok_hr( IToastNotification4_put_Priority( toast4, ToastNotificationPriority_High ), S_OK );
    ok_hr( IToastNotification4_get_Priority( toast4, &prio ), S_OK ); ok( prio == 1, "priority" );
    data = (void *)1; ok_hr( IToastNotification4_get_Data( toast4, &data ), S_OK ); ok( !data, "data" );
    IToastNotification4_Release( toast4 );
    IToastNotification_QueryInterface( toast, &IID_IToastNotification6, (void **)&toast6 );
    ok_hr( IToastNotification6_get_ExpiresOnReboot( toast6, &b ), S_OK ); ok( !b, "expires" );
    IToastNotification6_Release( toast6 );

    /* handlers */
    ok_hr( IToastNotification_add_Failed( toast, NULL, &token[0] ), E_INVALIDARG );
    ok_hr( IToastNotification_add_Failed( toast, &h.iface, NULL ), E_POINTER );
    ok_hr( IToastNotification_add_Failed( toast, &h.iface, &token[0] ), S_OK );
    ok_hr( IToastNotification_add_Failed( toast, &h2.iface, &token[1] ), S_OK );
    ok_hr( IToastNotification_add_Activated( toast, (void *)&other.iface, &token[2] ), S_OK );
    ok_hr( IToastNotification_add_Dismissed( toast, (void *)&other.iface, &token[3] ), S_OK );
    ok( token[0].value && token[1].value && token[0].value != token[1].value, "tokens" );
    ok( h.ref == 2 && h2.ref == 2 && other.ref == 3, "refs %ld %ld %ld", h.ref, h2.ref, other.ref );
    bad.value = 123456789; ok_hr( IToastNotification_remove_Failed( toast, bad ), S_OK );
    ok_hr( IToastNotification_remove_Failed( toast, token[1] ), S_OK );
    ok_hr( IToastNotification_remove_Failed( toast, token[1] ), S_OK );
    ok( h2.ref == 1, "h2 ref %ld", h2.ref );

    /* show: returns at once, Failed comes on another thread, once, with the reason */
    ok_hr( IToastNotificationManagerStatics_CreateToastNotifierWithId( statics, app, &notifier ), S_OK );
    ok_hr( IToastNotifier_Show( notifier, toast ), S_OK );
    ok( WaitForSingleObject( h.event, 5000 ) == 0, "no Failed event" );
    ok( h.error == (HRESULT)DISABLED, "error %#lx", (long)h.error );
    ok( h.tid && h.tid != GetCurrentThreadId(), "thread" );
    ok( h.sender == toast, "sender" );
    ok_hr( IToastNotifier_Hide( notifier, toast ), S_OK );
    Sleep( 200 );
    ok( h.calls == 1 && !h2.calls && !other.calls, "calls %ld %ld %ld", h.calls, h2.calls, other.calls );
    /* the program lets everything go right after Show() */
    ok_hr( IToastNotifier_Show( notifier, toast ), S_OK );
    IToastNotifier_Release( notifier );
    IXmlDocument_Release( doc );
    IToastNotification_Release( toast );
    ok( WaitForSingleObject( h.event, 5000 ) == 0, "no second Failed event" );
    Sleep( 200 );
    ok( h.ref == 1 && other.ref == 1, "handlers left: %ld %ld", h.ref, other.ref );
}

/* what a desktop program does from start to end; also the 1,000 rounds and the threads */
static struct handler counter;
static BOOL leak; /* to see that the count above finds it */
static HRESULT one_round(void)
{
    IToastNotificationManagerStatics *st = NULL;
    IToastNotificationManagerStatics2 *st2 = NULL;
    IToastNotificationHistory *history = NULL;
    IToastNotificationFactory *tf = NULL;
    IToastNotification *toast = NULL;
    IToastNotifier *notifier = NULL;
    IXmlDocumentIO *io = NULL;
    IXmlDocument *doc = NULL, *tmpl = NULL;
    IInspectable *insp = NULL;
    IXmlElement *root = NULL;
    EventRegistrationToken token;
    NotificationSetting setting;
    HSTRING cls = hs( XMLDOC ), xml = hs( simple );
    HRESULT hr;

    if (FAILED(hr = get_factory( MANAGER, &IID_IToastNotificationManagerStatics, (void **)&st ))) goto done;
    if (FAILED(hr = IToastNotificationManagerStatics_QueryInterface( st, &IID_IToastNotificationManagerStatics2, (void **)&st2 ))) goto done;
    if (FAILED(hr = IToastNotificationManagerStatics2_get_History( st2, &history ))) goto done;
    if (FAILED(hr = IToastNotificationHistory_ClearWithId( history, app ))) goto done;
    if (FAILED(hr = IToastNotificationManagerStatics_GetTemplateContent( st, 3, &tmpl ))) goto done;
    if (FAILED(hr = RoActivateInstance( cls, &insp ))) goto done;
    if (FAILED(hr = IInspectable_QueryInterface( insp, &IID_IXmlDocument, (void **)&doc ))) goto done;
    if (FAILED(hr = IInspectable_QueryInterface( insp, &IID_IXmlDocumentIO, (void **)&io ))) goto done;
    if (FAILED(hr = IXmlDocumentIO_LoadXml( io, xml ))) goto done;
    if (FAILED(hr = IXmlDocument_get_DocumentElement( doc, &root ))) goto done;
    if (FAILED(hr = get_factory( TOAST, &IID_IToastNotificationFactory, (void **)&tf ))) goto done;
    if (FAILED(hr = IToastNotificationFactory_CreateToastNotification( tf, doc, &toast ))) goto done;
    if (FAILED(hr = IToastNotification_add_Failed( toast, &counter.iface, &token ))) goto done;
    if (FAILED(hr = IToastNotificationManagerStatics_CreateToastNotifierWithId( st, app, &notifier ))) goto done;
    if (FAILED(hr = IToastNotifier_get_Setting( notifier, &setting ))) goto done;
    hr = IToastNotifier_Show( notifier, toast );
done:
    WindowsDeleteString( cls ); WindowsDeleteString( xml );
#define REL( p ) do { if (p) IUnknown_Release( (IUnknown *)p ); } while (0)
    REL( root ); REL( io ); REL( doc ); REL( tmpl ); REL( insp ); REL( tf ); REL( toast ); REL( notifier ); if (!leak) REL( history ); REL( st2 ); REL( st );
    return hr;
}

/* blocks in use in all heaps of the process: a leak of one object per round shows as 1,000 */
static LONG busy_blocks(void)
{
    HANDLE heaps[64];
    DWORD i, count = GetProcessHeaps( 64, heaps );
    LONG ret = 0;

    for (i = 0; i < count && i < 64; i++)
    {
        PROCESS_HEAP_ENTRY entry = { 0 };
        HeapLock( heaps[i] );
        while (HeapWalk( heaps[i], &entry )) if (entry.wFlags & PROCESS_HEAP_ENTRY_BUSY) ret++;
        HeapUnlock( heaps[i] );
    }
    return ret;
}

static void wait_calls( LONG want )
{
    int i;
    for (i = 0; i < 200 && counter.calls < want; i++) Sleep( 50 );
    ok( counter.calls == want, "%ld Failed events, want %ld", counter.calls, want );
    for (i = 0; i < 40 && counter.ref != 1; i++) Sleep( 50 );
    ok( counter.ref == 1, "%ld handler references left", counter.ref - 1 );
}

static DWORD WINAPI round_thread( void *arg )
{
    LONG bad = 0; int i;
    RoInitialize( (INT_PTR)arg & 1 ? RO_INIT_MULTITHREADED : RO_INIT_SINGLETHREADED );
    for (i = 0; i < 125; i++) if (FAILED(one_round())) bad++;
    RoUninitialize();
    return bad;
}

static void test_rounds(void)
{
    HANDLE threads[8];
    LONG mem[3];
    DWORD code, start;
    LONG bad = 0;
    int i;

    handler_init( &counter );
    for (i = 0; i < 200; i++) if (FAILED(one_round())) bad++;
    wait_calls( 200 );
    mem[0] = busy_blocks();
    start = GetTickCount();
    for (i = 0; i < 1000; i++) if (FAILED(one_round())) bad++;
    start = GetTickCount() - start;
    wait_calls( 1200 );
    mem[1] = busy_blocks();
    for (i = 0; i < 8; i++) threads[i] = CreateThread( NULL, 0, round_thread, (void *)(INT_PTR)i, 0, NULL );
    WaitForMultipleObjects( 8, threads, TRUE, 60000 );
    for (i = 0; i < 8; i++) { code = 1000; GetExitCodeThread( threads[i], &code ); bad += code; CloseHandle( threads[i] ); }
    wait_calls( 2200 );
    mem[2] = busy_blocks();
    ok( !bad, "%ld rounds failed", bad );
    printf( "1,000 rounds in %lu ms; %ld blocks in the heaps, after 1,000 rounds %+ld, after 1,000 more in 8 threads %+ld\n",
            start, mem[0], mem[1] - mem[0], mem[2] - mem[1] );
    ok( mem[1] - mem[0] < 40, "blocks are left behind" );
    ok( mem[2] - mem[1] < 500, "blocks are left behind" ); /* the threads leave some of their own */
}

/* agile: a notifier made in an STA goes to the MTA as the same pointer */
static DWORD WINAPI agile_thread( void *arg )
{
    IToastNotifier *notifier = NULL;
    HRESULT hr;
    RoInitialize( RO_INIT_MULTITHREADED );
    hr = CoGetInterfaceAndReleaseStream( ((void **)arg)[0], &IID_IToastNotifier, (void **)&notifier );
    ok_hr( hr, S_OK );
    ok( notifier == ((void **)arg)[1], "another pointer" );
    if (notifier) IToastNotifier_Release( notifier );
    RoUninitialize();
    return 0;
}
static void test_agile(void)
{
    IToastNotifier *notifier;
    void *args[2] = { NULL };
    HANDLE thread;
    ok_hr( IToastNotificationManagerStatics_CreateToastNotifierWithId( statics, app, &notifier ), S_OK );
    args[1] = notifier;
    ok_hr( CoMarshalInterThreadInterfaceInStream( &IID_IToastNotifier, (IUnknown *)notifier, (IStream **)&args[0] ), S_OK );
    if (args[0])
    {
        thread = CreateThread( NULL, 0, agile_thread, args, 0, NULL );
        ok( WaitForSingleObject( thread, 5000 ) == 0, "agile thread hangs" );
        CloseHandle( thread );
    }
    ok( IToastNotifier_Release( notifier ) == 0, "references after marshaling" );
}

/* toast.exe grow [leak]: the heaps after every 2,000 rounds */
static void test_growth(void)
{
    LONG last = 0, now;
    int i, j;

    handler_init( &counter );
    for (j = 0; j < 8; j++)
    {
        for (i = 0; i < 2000; i++) one_round();
        while (counter.calls < 2000 * (j + 1)) Sleep( 10 );
        Sleep( 100 );
        now = busy_blocks();
        printf( "%5d rounds: %ld blocks, %+ld\n", 2000 * (j + 1), now, now - last );
        last = now;
    }
}

/* ---- modes of their own: threads, weak references, rings, embedded zeros, ApiInformation ---- */

#define TOAST_XML L"<toast><visual><binding template=\"ToastGeneric\"><text id=\"1\">Hello</text><text id=\"2\">b</text></binding></visual></toast>"

static IXmlDocument *new_document( const WCHAR *xml )
{
    HSTRING cls = hs( XMLDOC ), str = hs( xml );
    IInspectable *insp = NULL;
    IXmlDocument *doc = NULL;
    IXmlDocumentIO *io;

    ok_hr( RoActivateInstance( cls, &insp ), S_OK );
    IInspectable_QueryInterface( insp, &IID_IXmlDocument, (void **)&doc );
    IInspectable_QueryInterface( insp, &IID_IXmlDocumentIO, (void **)&io );
    ok_hr( IXmlDocumentIO_LoadXml( io, str ), S_OK );
    IXmlDocumentIO_Release( io ); IInspectable_Release( insp );
    WindowsDeleteString( cls ); WindowsDeleteString( str );
    return doc;
}

static LONG WINAPI crash_filter( EXCEPTION_POINTERS *e )
{
    HMODULE mod = NULL;
    WCHAR name[MAX_PATH] = L"?";
    GetModuleHandleExW( GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, e->ExceptionRecord->ExceptionAddress, &mod );
    GetModuleFileNameW( mod, name, MAX_PATH );
    printf( "FAIL crash %#lx in %ls+%#lx\n", e->ExceptionRecord->ExceptionCode, name, (long)((char *)e->ExceptionRecord->ExceptionAddress - (char *)mod) );
    fflush( stdout );
    TerminateProcess( GetCurrentProcess(), 77 );
    return EXCEPTION_EXECUTE_HANDLER;
}

static void run_threads( LPTHREAD_START_ROUTINE proc, void *arg, int count )
{
    HANDLE threads[8];
    int i;
    for (i = 0; i < count; i++) threads[i] = CreateThread( NULL, 0, proc, arg, 0, NULL );
    ok( WaitForMultipleObjects( count, threads, TRUE, 60000 ) < WAIT_OBJECT_0 + count, "threads hang" );
    for (i = 0; i < count; i++) CloseHandle( threads[i] );
}

/* read: two threads only read the same document */
static DWORD WINAPI read_thread( void *arg )
{
    IXmlDocument *doc = arg;
    IXmlElement *element;
    int i, bad = 0;
    RoInitialize( RO_INIT_MULTITHREADED );
    for (i = 0; i < 200000; i++)
    {
        element = NULL;
        if (IXmlDocument_get_DocumentElement( doc, &element ) || !element) bad++;
        else IXmlElement_Release( element );
    }
    ok( !bad, "%d reads without the document element", bad );
    RoUninitialize();
    return 0;
}
static void test_read(void)
{
    IXmlDocument *doc = new_document( TOAST_XML );
    run_threads( read_thread, doc, 2 );
    ok( !IXmlDocument_Release( doc ), "references" );
}

/* mixed: eight threads use every kind of object of one document */
static IInspectable *box( const WCHAR *str )
{
    IPropertyValueStatics *pv;
    IInspectable *ret = NULL;
    HSTRING text = hs( str );
    if (SUCCEEDED(get_factory( L"Windows.Foundation.PropertyValue", &IID_IPropertyValueStatics, (void **)&pv )))
    {
        IPropertyValueStatics_CreateString( pv, text, &ret );
        IPropertyValueStatics_Release( pv );
    }
    WindowsDeleteString( text );
    return ret;
}
static DWORD WINAPI mixed_thread( void *arg )
{
    IXmlDocument *doc = arg, *owner, *doc2;
    IInspectable *uri, *value;
    HSTRING name = hs( L"n" ), text = hs( L"text" ), path = hs( L"//text" ), id = hs( L"id" ), str;
    int i;

    RoInitialize( RO_INIT_MULTITHREADED );
    uri = box( L"urn:x" );
    doc2 = new_document( L"<a/>" );
    for (i = 0; i < 1500; i++)
    {
        IXmlElement *root = NULL, *element = NULL, *element2 = NULL;
        IXmlNode *node, *parent, *copy = NULL, *out = NULL, *items[4];
        IXmlNodeSelector *selector;
        IXmlNodeSerializer *serializer;
        IXmlNamedNodeMap *map = NULL;
        IXmlNodeList *list = NULL;
        IIterable_IXmlNode *iterable;
        IIterator_IXmlNode *iterator;
        IXmlAttribute *attribute = NULL;
        IXmlText *t = NULL;
        IXmlCharacterData *data;
        UINT32 count, j;
        boolean more;

        if (IXmlDocument_get_DocumentElement( doc, &root ) || !root) { ok( 0, "no document element" ); break; }
        IXmlElement_QueryInterface( root, &IID_IXmlNode, (void **)&parent );
        IXmlElement_QueryInterface( root, &IID_IXmlNodeSelector, (void **)&selector );
        IXmlDocument_CreateElement( doc, name, &element );
        IXmlElement_SetAttribute( element, id, text );
        IXmlElement_SetAttributeNS( element, uri, name, text );
        IXmlElement_QueryInterface( element, &IID_IXmlNode, (void **)&node );
        if (SUCCEEDED(IXmlNode_AppendChild( parent, node, &out ))) IXmlNode_Release( out );
        IXmlDocument_CreateTextNode( doc, text, &t );
        IXmlText_QueryInterface( t, &IID_IXmlCharacterData, (void **)&data );
        IXmlCharacterData_AppendData( data, name );
        IXmlCharacterData_Release( data ); IXmlText_Release( t );
        IXmlNode_CloneNode( node, TRUE, &copy );
        if (copy) IXmlNode_Release( copy );
        copy = NULL;
        IXmlDocument_ImportNode( doc2, node, TRUE, &copy );
        if (copy) IXmlNode_Release( copy );
        IXmlElement_GetAttributeNode( element, id, &attribute );
        if (attribute) { str = NULL; IXmlAttribute_get_Value( attribute, &str ); WindowsDeleteString( str ); IXmlAttribute_Release( attribute ); }
        IXmlNode_get_Attributes( node, &map );
        if (map) { IXmlNode *item = NULL; IXmlNamedNodeMap_Item( map, 0, &item ); if (item) IXmlNode_Release( item ); IXmlNamedNodeMap_Release( map ); }
        if (SUCCEEDED(IXmlNodeSelector_SelectNodesNS( selector, path, NULL, &list )) && list)
        {
            IXmlNodeList_QueryInterface( list, &IID_IIterable_IXmlNode, (void **)&iterable );
            if (SUCCEEDED(IIterable_IXmlNode_First( iterable, &iterator )))
            {
                IIterator_IXmlNode_MoveNext( iterator, &more );
                count = 0;
                IIterator_IXmlNode_GetMany( iterator, 4, items, &count );
                for (j = 0; j < count; j++) if (items[j]) IXmlNode_Release( items[j] );
                IIterator_IXmlNode_Release( iterator );
            }
            IIterable_IXmlNode_Release( iterable );
            IXmlNodeList_Release( list );
        }
        IXmlDocument_CreateElementNS( doc, uri, name, &element2 );
        if (element2) IXmlElement_Release( element2 );
        value = NULL; IXmlNode_get_LocalName( node, &value ); if (value) IInspectable_Release( value );
        owner = NULL; IXmlNode_get_OwnerDocument( node, &owner ); if (owner) IXmlDocument_Release( owner );
        if (!(i % 10))
        {
            IXmlDocument_QueryInterface( doc, &IID_IXmlNodeSerializer, (void **)&serializer );
            str = NULL; IXmlNodeSerializer_GetXml( serializer, &str ); WindowsDeleteString( str );
            IXmlNodeSerializer_Release( serializer );
        }
        out = NULL;
        ok( IXmlNode_RemoveChild( parent, node, &out ) == S_OK, "RemoveChild" );
        if (out) IXmlNode_Release( out );
        IXmlNode_Release( node ); IXmlElement_Release( element );
        IXmlNodeSelector_Release( selector ); IXmlNode_Release( parent ); IXmlElement_Release( root );
    }
    IXmlDocument_Release( doc2 ); if (uri) IInspectable_Release( uri );
    WindowsDeleteString( name ); WindowsDeleteString( text ); WindowsDeleteString( path ); WindowsDeleteString( id );
    RoUninitialize();
    return 0;
}
static void test_mixed(void)
{
    IXmlDocument *doc = new_document( TOAST_XML );
    IXmlNodeSerializer *serializer;
    HSTRING before = NULL, after = NULL;
    INT32 order = 1;

    IXmlDocument_QueryInterface( doc, &IID_IXmlNodeSerializer, (void **)&serializer );
    IXmlNodeSerializer_GetXml( serializer, &before );
    run_threads( mixed_thread, doc, 8 );
    IXmlNodeSerializer_GetXml( serializer, &after );
    WindowsCompareStringOrdinal( before, after, &order );
    ok( !order, "the document is not as before" );
    WindowsDeleteString( before ); WindowsDeleteString( after );
    IXmlNodeSerializer_Release( serializer );
    ok( !IXmlDocument_Release( doc ), "references" );
}

/* show: the Failed handler reads its toast's document while the program goes on with it */
static HRESULT WINAPI reader_invoke( ITypedEventHandler_ToastNotification_ToastFailedEventArgs *iface, IToastNotification *sender, IToastFailedEventArgs *args )
{
    IXmlNodeSerializer *serializer;
    IXmlElement *element = NULL;
    IXmlDocument *doc;
    HSTRING str = NULL;
    IToastNotification_get_Content( sender, &doc );
    IXmlDocument_get_DocumentElement( doc, &element );
    if (element) IXmlElement_Release( element );
    IXmlDocument_QueryInterface( doc, &IID_IXmlNodeSerializer, (void **)&serializer );
    IXmlNodeSerializer_GetXml( serializer, &str );
    WindowsDeleteString( str );
    IXmlNodeSerializer_Release( serializer ); IXmlDocument_Release( doc );
    InterlockedIncrement( &((struct handler *)iface)->calls );
    return S_OK;
}
static void test_show(void)
{
    ITypedEventHandler_ToastNotification_ToastFailedEventArgsVtbl vtbl = h_vtbl;
    EventRegistrationToken token;
    IToastNotifier *notifier;
    int i, j, bad = 0;

    handler_init( &counter );
    vtbl.Invoke = reader_invoke;
    counter.iface.lpVtbl = &vtbl;
    IToastNotificationManagerStatics_CreateToastNotifierWithId( statics, app, &notifier );
    for (i = 0; i < 300; i++)
    {
        IXmlDocument *doc = new_document( TOAST_XML );
        IToastNotification *toast;
        IToastNotificationFactory_CreateToastNotification( toasts, doc, &toast );
        IToastNotification_add_Failed( toast, &counter.iface, &token );
        IToastNotifier_Show( notifier, toast );
        for (j = 0; j < 200; j++)
        {
            IXmlElement *element = NULL;
            if (IXmlDocument_get_DocumentElement( doc, &element ) || !element) bad++;
            else IXmlElement_Release( element );
        }
        IToastNotification_Release( toast ); IXmlDocument_Release( doc );
    }
    ok( !bad, "%d reads without the document element", bad );
    wait_calls( 300 );
    IToastNotifier_Release( notifier );
}

/* badns: a query whose namespaces are refused fails, does not run and leaves the lock as it was */
static DWORD WINAPI badns_thread( void *arg )
{
    HSTRING path = hs( L"//text" );
    IXmlDocument *doc = arg;
    IXmlNodeSelector *selector;
    IInspectable *bad, *good;
    int i, wrong = 0;

    RoInitialize( RO_INIT_MULTITHREADED );
    bad = box( L"http://not.a.declaration" );
    good = box( L"xmlns:x='urn:x'" );
    if (!doc) doc = new_document( TOAST_XML );
    else IXmlDocument_AddRef( doc );
    IXmlDocument_QueryInterface( doc, &IID_IXmlNodeSelector, (void **)&selector );
    for (i = 0; i < 5000; i++)
    {
        IXmlNodeList *list = (void *)1;
        IXmlNode *node = (void *)1;
        if (SUCCEEDED(IXmlNodeSelector_SelectNodesNS( selector, path, bad, &list )) || list) wrong++;
        if (SUCCEEDED(IXmlNodeSelector_SelectSingleNodeNS( selector, path, bad, &node )) || node) wrong++;
        if (i % 100) continue;
        list = NULL; node = NULL;
        if (FAILED(IXmlNodeSelector_SelectNodesNS( selector, path, good, &list )) || !list) wrong++; else IXmlNodeList_Release( list );
        if (FAILED(IXmlNodeSelector_SelectSingleNodeNS( selector, path, good, &node )) || !node) wrong++; else IXmlNode_Release( node );
    }
    ok( !wrong, "%d wrong answers of queries with namespaces", wrong );
    IInspectable_Release( bad ); IInspectable_Release( good );
    IXmlNodeSelector_Release( selector ); IXmlDocument_Release( doc );
    WindowsDeleteString( path );
    RoUninitialize();
    return 0;
}
static void test_badns(void)
{
    IXmlDocument *doc = new_document( TOAST_XML );
    HANDLE threads[4];
    DWORD ret;
    int i;

    /* on one thread, then another one must still get in */
    badns_thread( doc );
    threads[0] = CreateThread( NULL, 0, read_thread, doc, 0, NULL );
    ret = WaitForSingleObject( threads[0], 10000 );
    ok( ret == 0, "HANG: another thread does not get the lock" );
    CloseHandle( threads[0] );
    if (ret) return;
    for (i = 0; i < 4; i++) threads[i] = CreateThread( NULL, 0, i < 2 ? read_thread : badns_thread, i == 3 ? NULL : doc, 0, NULL );
    ret = WaitForMultipleObjects( 4, threads, TRUE, 30000 );
    ok( ret < 4, "HANG: readers and queries that fail" );
    for (i = 0; i < 4; i++) CloseHandle( threads[i] );
    if (ret < 4) ok( !IXmlDocument_Release( doc ), "references" );
}

/* foreign: while a method asks an object of the program, other threads can use the documents */
static IXmlDocument *foreign_doc;
static LONG foreign_calls;
static DWORD WINAPI foreign_reader( void *arg )
{
    IXmlElement *element = NULL;
    RoInitialize( RO_INIT_MULTITHREADED );
    IXmlDocument_get_DocumentElement( foreign_doc, &element );
    if (element) IXmlElement_Release( element );
    RoUninitialize();
    return 0;
}
static void foreign_check(void)
{
    HANDLE thread = CreateThread( NULL, 0, foreign_reader, NULL, 0, NULL );
    ok( WaitForSingleObject( thread, 5000 ) == 0, "a call into the program is made under the lock" );
    CloseHandle( thread );
    InterlockedIncrement( &foreign_calls );
}
static HRESULT WINAPI f_qi( void *iface, REFIID iid, void **out ) { foreign_check(); *out = iface; return S_OK; }
static ULONG WINAPI f_ref( void *iface ) { return 2; }
static HRESULT WINAPI f_string( IPropertyValue *iface, HSTRING *value ) { foreign_check(); *value = hs( L"urn:y" ); return S_OK; }
static HRESULT WINAPI f_uint( IXmlLoadSettings *iface, UINT32 *value ) { foreign_check(); *value = 256; return S_OK; }
static HRESULT WINAPI f_bool( IXmlLoadSettings *iface, boolean *value ) { foreign_check(); *value = FALSE; return S_OK; }
static void test_foreign(void)
{
    IPropertyValueVtbl pv = { 0 };
    IXmlLoadSettingsVtbl sv = { 0 };
    IPropertyValue value = { &pv };
    IXmlLoadSettings settings = { &sv };
    IInspectable *obj = (IInspectable *)&value;
    HSTRING name = hs( L"n" ), path = hs( L"//text" ), xml = hs( L"<a/>" );
    IXmlDocument *doc = foreign_doc = new_document( TOAST_XML );
    IXmlNamedNodeMap *map; IXmlAttribute *attribute; IXmlElement *element, *root; IXmlDocumentIO *io;
    IXmlNodeSelector *selector; IXmlNodeList *list; IXmlNode *node, *out;

    pv.QueryInterface = (void *)f_qi; pv.AddRef = pv.Release = (void *)f_ref; pv.GetString = f_string;
    sv.QueryInterface = (void *)f_qi; sv.AddRef = sv.Release = (void *)f_ref; sv.get_MaxElementDepth = f_uint;
    sv.get_ProhibitDtd = sv.get_ResolveExternals = sv.get_ValidateOnParse = sv.get_ElementContentWhiteSpace = f_bool;

    IXmlDocument_get_DocumentElement( doc, &root );
    IXmlElement_QueryInterface( root, &IID_IXmlNode, (void **)&node );
    IXmlElement_QueryInterface( root, &IID_IXmlNodeSelector, (void **)&selector );
    IXmlDocument_QueryInterface( doc, &IID_IXmlDocumentIO, (void **)&io );
    element = NULL; IXmlDocument_CreateElementNS( doc, obj, name, &element ); REL( element );
    attribute = NULL; IXmlDocument_CreateAttributeNS( doc, obj, name, &attribute ); REL( attribute );
    IXmlElement_SetAttributeNS( root, obj, name, name );
    attribute = NULL; IXmlElement_GetAttributeNodeNS( root, obj, name, &attribute ); REL( attribute );
    IXmlElement_RemoveAttributeNS( root, obj, name );
    IXmlNode_get_Attributes( node, &map );
    out = NULL; IXmlNamedNodeMap_GetNamedItemNS( map, obj, name, &out ); REL( out );
    out = NULL; IXmlNamedNodeMap_RemoveNamedItemNS( map, obj, name, &out ); REL( out );
    out = NULL; IXmlNodeSelector_SelectSingleNodeNS( selector, path, obj, &out ); REL( out );
    list = NULL; IXmlNodeSelector_SelectNodesNS( selector, path, obj, &list ); REL( list );
    IXmlNode_put_NodeValue( node, obj );
    out = NULL; IXmlNode_AppendChild( node, (IXmlNode *)obj, &out );
    out = NULL; IXmlNode_InsertBefore( node, (IXmlNode *)obj, (IXmlNode *)obj, &out );
    out = NULL; IXmlNode_ReplaceChild( node, (IXmlNode *)obj, (IXmlNode *)obj, &out );
    out = NULL; IXmlNode_RemoveChild( node, (IXmlNode *)obj, &out );
    out = NULL; IXmlDocument_ImportNode( doc, (IXmlNode *)obj, TRUE, &out );
    out = NULL; IXmlNamedNodeMap_SetNamedItem( map, (IXmlNode *)obj, &out );
    attribute = NULL; IXmlElement_SetAttributeNode( root, (IXmlAttribute *)obj, &attribute );
    attribute = NULL; IXmlElement_RemoveAttributeNode( root, (IXmlAttribute *)obj, &attribute );
    ok_hr( IXmlDocumentIO_LoadXmlWithSettings( io, xml, &settings ), S_OK );
    ok( foreign_calls >= 33, "%ld calls into the program", foreign_calls );
    printf( "%ld calls into the program\n", foreign_calls );
    REL( map ); REL( io ); REL( selector ); REL( node ); REL( root ); REL( doc );
    WindowsDeleteString( name ); WindowsDeleteString( path ); WindowsDeleteString( xml );
}

/* weak: IWeakReferenceSource, and Resolve() against the last Release() */
static void check_weak( const char *what, IUnknown *obj, REFIID iid )
{
    IWeakReferenceSource *source = NULL;
    IWeakReference *weak = NULL, *weak2 = NULL;
    IInspectable *res;
    IUnknown *unk;
    HRESULT hr;

    hr = IUnknown_QueryInterface( obj, &IID_IWeakReferenceSource, (void **)&source );
    ok( hr == S_OK, "%s: no IWeakReferenceSource, %#lx", what, (long)hr );
    if (hr) return;
    ok( IWeakReferenceSource_QueryInterface( source, &IID_IUnknown, (void **)&unk ) == S_OK, "%s: identity", what );
    IUnknown_Release( unk );
    IUnknown_QueryInterface( obj, &IID_IUnknown, (void **)&res );
    ok( (void *)unk == (void *)res, "%s: another identity", what );
    IInspectable_Release( res );
    ok_hr( IWeakReferenceSource_GetWeakReference( source, NULL ), E_POINTER );
    ok_hr( IWeakReferenceSource_GetWeakReference( source, &weak ), S_OK );
    ok_hr( IWeakReferenceSource_GetWeakReference( source, &weak2 ), S_OK );
    ok( weak == weak2, "%s: two weak references", what );
    IWeakReference_Release( weak2 );
    IWeakReferenceSource_Release( source );
    ok_hr( IWeakReference_Resolve( weak, iid, NULL ), E_POINTER );
    res = NULL;
    ok_hr( IWeakReference_Resolve( weak, iid, &res ), S_OK );
    ok( (void *)res == (void *)obj, "%s: resolved %p, want %p", what, res, obj );
    if (res) IInspectable_Release( res );
    res = (void *)1;
    ok_hr( IWeakReference_Resolve( weak, &IID_IStream, &res ), E_NOINTERFACE );
    ok( !res, "%s: object with an error", what );
    ok( !IUnknown_Release( obj ), "%s: the weak reference keeps the object", what );
    res = (void *)1;
    ok_hr( IWeakReference_Resolve( weak, iid, &res ), S_OK );
    ok( !res, "%s: an object that is gone", what );
    ok( !IWeakReference_Release( weak ), "%s: references of the weak reference", what );
}
static IWeakReference *volatile race_weak;
static volatile LONG race_round, race_done;
static LONG race_hits, race_misses;
static const IID *race_iid;
static DWORD WINAPI race_thread( void *arg )
{
    LONG round = 0;
    for (;;)
    {
        IInspectable *res = NULL;
        while (race_round == round) SwitchToThread();
        if ((round = race_round) < 0) return 0;
        do
        {
            if (FAILED(IWeakReference_Resolve( race_weak, race_iid, &res ))) ok( 0, "Resolve" );
            if (res) { HSTRING str = NULL; IInspectable_GetRuntimeClassName( res, &str ); WindowsDeleteString( str ); IInspectable_Release( res ); InterlockedIncrement( &race_hits ); }
        } while (res);
        InterlockedIncrement( &race_misses );
        InterlockedIncrement( &race_done );
    }
}
static IUnknown *new_notifier(void) { IToastNotifier *n = NULL; IToastNotificationManagerStatics_CreateToastNotifierWithId( statics, app, &n ); return (IUnknown *)n; }
static IUnknown *new_doc(void)
{
    HSTRING cls = hs( XMLDOC );
    IInspectable *insp = NULL;
    IXmlDocument *doc = NULL;
    RoActivateInstance( cls, &insp ); WindowsDeleteString( cls );
    IInspectable_QueryInterface( insp, &IID_IXmlDocument, (void **)&doc ); IInspectable_Release( insp );
    return (IUnknown *)doc;
}
static void race( const char *what, IUnknown *(*create)(void), REFIID iid, int rounds )
{
    HANDLE threads[2];
    LONG blocks = 0;
    int i, j;

    race_iid = iid; race_round = race_hits = race_misses = 0;
    for (i = 0; i < 2; i++) threads[i] = CreateThread( NULL, 0, race_thread, NULL, 0, NULL );
    for (i = 1; i <= rounds; i++)
    {
        IUnknown *obj = create();
        IWeakReferenceSource *source;
        IWeakReference *weak;
        if (i == 200) blocks = busy_blocks();
        IUnknown_QueryInterface( obj, &IID_IWeakReferenceSource, (void **)&source );
        IWeakReferenceSource_GetWeakReference( source, &weak );
        IWeakReferenceSource_Release( source );
        race_weak = weak; race_done = 0;
        InterlockedExchange( &race_round, i );
        for (j = 0; j < i % 300; j++) YieldProcessor();
        IUnknown_Release( obj );
        while (race_done < 2) SwitchToThread();
        ok( !IWeakReference_Release( weak ), "references of the weak reference" );
    }
    InterlockedExchange( &race_round, -1 );
    WaitForMultipleObjects( 2, threads, TRUE, 10000 );
    blocks = busy_blocks() - blocks;
    printf( "%s: %d rounds, %ld times the object, %ld times gone, %+ld blocks\n", what, rounds, race_hits, race_misses, blocks );
    ok( race_hits > 0 && race_misses == 2 * rounds, "the race was not run" );
    ok( blocks < 40, "blocks are left behind" );
}
static void test_weak(void)
{
    IXmlDocument *doc = new_document( TOAST_XML );
    IToastNotification *toast = NULL;
    IXmlElement *element = NULL;
    IXmlNodeList *list = NULL;
    IXmlNode *node;
    IUnknown *unk;

    IToastNotificationFactory_CreateToastNotification( toasts, doc, &toast );
    check_weak( "toast", (IUnknown *)toast, &IID_IToastNotification );
    check_weak( "notifier", new_notifier(), &IID_IToastNotifier );
    IXmlDocument_get_DocumentElement( doc, &element );
    IXmlElement_QueryInterface( element, &IID_IXmlNode, (void **)&node );
    IXmlNode_get_ChildNodes( node, &list ); IXmlNode_Release( node );
    check_weak( "list", (IUnknown *)list, &IID_IXmlNodeList );
    check_weak( "element", (IUnknown *)element, &IID_IXmlElement );
    check_weak( "document", (IUnknown *)doc, &IID_IXmlDocument );
    ok_hr( IToastNotificationManagerStatics_QueryInterface( statics, &IID_IWeakReferenceSource, (void **)&unk ), E_NOINTERFACE );
    race( "notifier", new_notifier, &IID_IToastNotifier, 30000 );
    race( "document", new_doc, &IID_IXmlDocument, 10000 );
}

/* cycle: a node can't go into itself or into a node below it; without the check the call never returns */
static void test_cycle(void)
{
    IXmlDocument *doc = new_document( TOAST_XML ), *other = new_document( L"<x/>" );
    IXmlDocumentFragment *fragment = NULL;
    IXmlElement *root, *element = NULL;
    IXmlNode *a, *b, *c, *frag, *n, *out;
    IXmlNodeSerializer *serializer;
    HSTRING name = hs( L"n" ), str = NULL;

    IXmlDocument_get_DocumentElement( doc, &root );
    IXmlElement_QueryInterface( root, &IID_IXmlNode, (void **)&a );
    IXmlNode_get_FirstChild( a, &b ); IXmlNode_get_FirstChild( b, &c );
    ok_hr( IXmlNode_AppendChild( a, a, &out ), E_FAIL ); ok( !out, "node" );
    ok_hr( IXmlNode_AppendChild( b, a, &out ), E_FAIL );
    ok_hr( IXmlNode_AppendChild( c, a, &out ), E_FAIL );
    ok_hr( IXmlNode_AppendChild( c, b, &out ), E_FAIL );
    ok_hr( IXmlNode_InsertBefore( b, a, c, &out ), E_FAIL );
    ok_hr( IXmlNode_InsertBefore( b, b, c, &out ), E_FAIL );
    ok_hr( IXmlNode_ReplaceChild( b, a, c, &out ), E_FAIL );
    /* a fragment into an element that it holds */
    IXmlDocument_CreateDocumentFragment( doc, &fragment );
    IXmlDocumentFragment_QueryInterface( fragment, &IID_IXmlNode, (void **)&frag );
    IXmlDocument_CreateElement( doc, name, &element );
    IXmlElement_QueryInterface( element, &IID_IXmlNode, (void **)&n );
    ok_hr( IXmlNode_AppendChild( frag, n, &out ), S_OK ); REL( out );
    ok_hr( IXmlNode_AppendChild( n, frag, &out ), E_FAIL );
    /* what is allowed still works: down and up again, the fragment into the tree */
    ok_hr( IXmlNode_AppendChild( c, frag, &out ), S_OK ); REL( out );
    ok_hr( IXmlNode_AppendChild( a, c, &out ), S_OK ); REL( out );
    ok_hr( IXmlNode_AppendChild( b, c, &out ), S_OK ); REL( out );
    IXmlDocument_QueryInterface( doc, &IID_IXmlNodeSerializer, (void **)&serializer );
    ok_hr( IXmlNodeSerializer_GetXml( serializer, &str ), S_OK );
    ok( hs_is( str, L"<toast><visual><binding template=\"ToastGeneric\"><text id=\"1\">Hello</text><text id=\"2\">b</text><n/></binding></visual></toast>" ), "tree" );
    REL( serializer ); REL( n ); REL( element ); REL( frag ); REL( fragment ); REL( c ); REL( b ); REL( a ); REL( root ); REL( other ); REL( doc );
    WindowsDeleteString( name );
}

/* zero: a zero inside a string */
static void test_zero(void)
{
    static const WCHAR xml[] = L"<a>x</a>\0<junk", text[] = L"ab\0cd";
    IXmlDocument *doc = new_document( TOAST_XML );
    IXmlDocumentIO *io;
    IXmlElement *root = NULL;
    IXmlText *t = NULL;
    IXmlCharacterData *data;
    HSTRING str, name = NULL;
    UINT32 len = 0;

    IXmlDocument_QueryInterface( doc, &IID_IXmlDocumentIO, (void **)&io );
    WindowsCreateString( xml, ARRAYSIZE(xml) - 1, &str );
    ok_hr( IXmlDocumentIO_LoadXml( io, str ), 0xc00ce51f );
    WindowsDeleteString( str );
    IXmlDocument_get_DocumentElement( doc, &root );
    ok( !!root, "the document lost its content" );
    if (root) { IXmlElement_get_TagName( root, &name ); ok( hs_is( name, L"toast" ), "content" ); IXmlElement_Release( root ); }
    WindowsCreateString( text, ARRAYSIZE(text) - 1, &str );
    ok_hr( IXmlDocument_CreateTextNode( doc, str, &t ), S_OK );
    WindowsDeleteString( str );
    IXmlText_QueryInterface( t, &IID_IXmlCharacterData, (void **)&data );
    IXmlCharacterData_get_Length( data, &len );
    ok( len == 2, "length %u: MSXML ends the text at the zero", len );
    REL( data ); REL( t ); REL( io ); REL( doc );
}

/* present: ApiInformation says the same as activation, with NEUTRON_TOAST=0 too */
typedef struct { void *base[6]; HRESULT (WINAPI *IsTypePresent)( void *, HSTRING, BOOLEAN * ); } api_information_vtbl;
static void test_present(void)
{
    static const WCHAR *names[] = { MANAGER, TOAST, XMLDOC, SETTINGS, L"Windows.Foundation.PropertyValue", L"Windows.No.Such.Class" };
    static const IID iid = { 0x997439fe, 0xf681, 0x4a11, { 0xb4, 0x16, 0xc1, 0x3a, 0x47, 0xe8, 0xba, 0x36 } };
    api_information_vtbl **api;
    IUnknown *unk;
    HRESULT hr;
    int i;

    ok_hr( hr = get_factory( L"Windows.Foundation.Metadata.ApiInformation", &iid, (void **)&api ), S_OK );
    if (hr) return;
    for (i = 0; i < ARRAYSIZE(names); i++)
    {
        HSTRING name = hs( names[i] );
        BOOLEAN present = 9;
        ok_hr( (*api)->IsTypePresent( api, name, &present ), S_OK );
        WindowsDeleteString( name );
        hr = get_factory( names[i], &IID_IActivationFactory, (void **)&unk );
        if (unk) IUnknown_Release( unk );
        printf( "%ls: present %d, activation %#lx\n", names[i], present, (long)hr );
        ok( present == (hr == S_OK), "ApiInformation and activation differ" );
    }
}

/* handler: a handler that is not agile. RoGetAgileReference() has no proxy for its interface, so a
 * runtime can only call it directly; prints what there is. */
static HRESULT WINAPI plain_qi( ITypedEventHandler_ToastNotification_ToastFailedEventArgs *iface, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IAgileObject )) { *out = NULL; return E_NOINTERFACE; }
    return h_qi( iface, iid, out );
}
static void test_handler(void)
{
    ITypedEventHandler_ToastNotification_ToastFailedEventArgsVtbl vtbl = h_vtbl;
    IAgileReference *ref = NULL;
    EventRegistrationToken token;
    IToastNotification *toast;
    IToastNotifier *notifier;
    IXmlDocument *doc = new_document( TOAST_XML );
    HRESULT hr;

    handler_init( &counter );
    vtbl.QueryInterface = plain_qi;
    counter.iface.lpVtbl = &vtbl;
    hr = RoGetAgileReference( AGILEREFERENCE_DEFAULT, &IID_ITypedEventHandler_ToastNotification_ToastFailedEventArgs, (IUnknown *)&counter.iface, &ref );
    printf( "RoGetAgileReference: %#lx\n", (long)hr );
    if (ref) IAgileReference_Release( ref );
    IToastNotificationFactory_CreateToastNotification( toasts, doc, &toast );
    IToastNotificationManagerStatics_CreateToastNotifierWithId( statics, app, &notifier );
    ok_hr( IToastNotification_add_Failed( toast, &counter.iface, &token ), S_OK );
    IToastNotifier_Show( notifier, toast );
    IToastNotification_Release( toast ); IToastNotifier_Release( notifier ); IXmlDocument_Release( doc );
    wait_calls( 1 );
    printf( "called on %s thread\n", counter.tid == GetCurrentThreadId() ? "its own" : "another" );
}

static const struct { const char *name; void (*test)(void); } modes[] =
{
    { "read", test_read }, { "mixed", test_mixed }, { "show", test_show }, { "badns", test_badns }, { "foreign", test_foreign }, { "weak", test_weak },
    { "cycle", test_cycle }, { "zero", test_zero }, { "present", test_present }, { "handler", test_handler },
};

int main( int argc, char **argv )
{
    static const WCHAR *names[] = { MANAGER, TOAST, XMLDOC, SETTINGS };
    BOOL absent = argc > 1 && !strcmp( argv[1], "absent" );
    IUnknown *unk;
    HRESULT hr;
    int i;

    hr = RoInitialize( argc > 1 && !strcmp( argv[1], "mta" ) ? RO_INIT_MULTITHREADED : RO_INIT_SINGLETHREADED );
    ok( SUCCEEDED(hr), "RoInitialize %#lx", (long)hr );
    leak = argc > 1 && !strcmp( argv[argc - 1], "leak" );
    app = hs( L"Lab.Toast.Test" );
    if (argc > 1 && !strcmp( argv[1], "grow" )) { test_growth(); return 0; }
    for (i = 0; argc > 1 && i < ARRAYSIZE(modes); i++)
    {
        if (strcmp( argv[1], modes[i].name )) continue;
        SetUnhandledExceptionFilter( crash_filter );
        get_factory( MANAGER, &IID_IToastNotificationManagerStatics, (void **)&statics );
        get_factory( TOAST, &IID_IToastNotificationFactory, (void **)&toasts );
        modes[i].test();
        printf( "%s: %d checks, %d failures\n", argv[1], checks, failures );
        return failures;
    }
    for (i = 0; i < 4; i++)
    {
        hr = get_factory( names[i], &IID_IActivationFactory, (void **)&unk );
        printf( "%ls: %#lx %s\n", names[i], (long)hr, unk ? "object" : "NULL" );
        ok( hr == (absent ? REGDB_E_CLASSNOTREG : S_OK), "activation" );
        if (unk) IUnknown_Release( unk );
    }
    if (!absent && SUCCEEDED(get_factory( MANAGER, &IID_IToastNotificationManagerStatics, (void **)&statics )) &&
        SUCCEEDED(get_factory( MANAGER, &IID_IToastNotificationManagerStatics2, (void **)&statics2 )) &&
        SUCCEEDED(get_factory( TOAST, &IID_IToastNotificationFactory, (void **)&toasts )))
    {
        test_xml(); puts( "xml done" );
        test_templates(); puts( "templates done" );
        test_manager(); puts( "manager done" );
        test_toast(); puts( "toast done" );
        test_agile(); puts( "agile done" ); fflush( stdout );
        test_rounds();
    }
    printf( "%d checks, %d failures\n", checks, failures );
    return failures;
}
