#include "model.h"

typedef struct Item Item;
typedef struct Dialog Dialog;
typedef struct Events Events;
typedef struct OleWindow OleWindow;

struct Item {
    const struct {
        void *query, *addRef;
        U (CALLBACK *release)(Item*);
        void *bind, *parent;
        I (CALLBACK *name)(Item*,U,W**);
    } *api;
};
struct Dialog {
    const struct {
        I (CALLBACK *query)(Dialog*,const GUID*,void**);
        void *addRef;
        U (CALLBACK *release)(Dialog*);
        I (CALLBACK *show)(Dialog*,H);
        void *setTypes, *setType, *getType;
        I (CALLBACK *advise)(Dialog*,Events*,U*);
        I (CALLBACK *unadvise)(Dialog*,U);
        I (CALLBACK *setOptions)(Dialog*,U);
        I (CALLBACK *getOptions)(Dialog*,U*);
        void *setDefaultFolder;
        I (CALLBACK *setFolder)(Dialog*,Item*);
        void *getFolder, *getSelection, *setFileName, *getFileName;
        I (CALLBACK *setTitle)(Dialog*,S);
        I (CALLBACK *setOkLabel)(Dialog*,S);
        void *setFileNameLabel;
        I (CALLBACK *result)(Dialog*,Item**);
        I (CALLBACK *addPlace)(Dialog*,Item*,I);
    } *api;
};
struct OleWindow {
    const struct {
        void *query, *addRef;
        U (CALLBACK *release)(OleWindow*);
        I (CALLBACK *getWindow)(OleWindow*,H*);
    } *api;
};
typedef struct {
        I (CALLBACK *query)(Events*,const GUID*,void**);
        U (CALLBACK *addRef)(Events*);
        U (CALLBACK *release)(Events*);
        I (CALLBACK *accept)(Events*,Dialog*);
        I (CALLBACK *changing)(Events*,Dialog*,Item*);
        I (CALLBACK *changed)(Events*,Dialog*);
        I (CALLBACK *selection)(Events*,Dialog*);
        I (CALLBACK *sharing)(Events*,Dialog*,Item*,U*);
        I (CALLBACK *type)(Events*,Dialog*);
        I (CALLBACK *overwrite)(Events*,Dialog*,Item*,U*);
} EventsApi;
struct Events {
    const EventsApi *api;
    U references;
    H owner;
};
static const GUID fileOpen={0xdc1c5a9c,0xe88a,0x4dde,{0xa5,0xa1,0x60,0xf8,0x2a,0x20,0xae,0xf7}};
static const GUID fileDialog={0x42f85136,0xdb7e,0x439c,{0x85,0xf1,0xe4,0x07,0x5d,0x13,0x5f,0xc8}};
static const GUID shellItem={0x43826d1e,0xe718,0x42ee,{0xbc,0x55,0xa1,0xe2,0x61,0xc3,0x7b,0xfe}};
static const GUID fileEvents={0x973510db,0x7d7f,0x452b,{0x89,0x75,0x74,0xa8,0x58,0x28,0xd3,0x54}};
static const GUID unknown={0,0,0,{0xc0,0,0,0,0,0,0,0x46}};
static const GUID oleWindow={0x00000114,0,0,{0xc0,0,0,0,0,0,0,0x46}};
enum {
    PICK_FOLDERS=0x20, FORCE_FILESYSTEM=0x40, NO_CHANGE_DIR=0x8,
    PATH_MUST_EXIST=0x800, HIDE_RECENT=0x20000, HIDE_PINNED=0x40000,
    NO_DEREFERENCE_LINKS=0x100000, NO_ADD_TO_RECENT=0x2000000,
    NO_INTERFACE=(I)0x80004002u, FOLDER_DENIED=(I)0x80070005u,
    DIALOG_CANCELLED=(I)0x800704c7u
};
static I guid_equal(const GUID *a,const GUID *b) {
    const B *left=(const B*)a,*right=(const B*)b;
    for(U i=0;i<sizeof(*a);i++) if(left[i]!=right[i]) return 0;
    return 1;
}
static U CALLBACK retain(Events *events) { return __atomic_add_fetch(&events->references,1,__ATOMIC_RELAXED); }
static U CALLBACK drop(Events *events) {
    U count=__atomic_sub_fetch(&events->references,1,__ATOMIC_ACQ_REL);
    if(!count) release(events);
    return count;
}
static I CALLBACK query_events(Events *events,const GUID *iid,void **out) {
    *out=0;
    if(!guid_equal(iid,&unknown) && !guid_equal(iid,&fileEvents)) return NO_INTERFACE;
    *out=events;
    retain(events);
    return 0;
}
static I item_path(Item *item,W *out,size_t capacity) {
    W *name=0;
    I result=item && item->api->name(item,0x80058000u,&name)>=0 && name &&
        normalize_local_dir(name,out,capacity);
    CoTaskMemFree(name);
    return result;
}
static I chosen_path(Dialog *dialog,W *out,size_t capacity) {
    Item *item=0;
    if(dialog->api->result(dialog,&item)<0 || !item) return 0;
    I okay=item_path(item,out,capacity);
    item->api->release(item);
    return okay;
}
static void restriction(Events *events,Dialog *dialog) {
    OleWindow *window=0;
    H owner=events->owner;
    if(dialog->api->query(dialog,&oleWindow,(void**)&window)>=0 && window) {
        H native=0;
        if(window->api->getWindow(window,&native)>=0 && native) owner=native;
        window->api->release(window);
    }
    MessageBoxW(owner,S_("请选择实际存在的本地磁盘目录。网络位置、云同步目录和重定向目录不可选。"),
        S_("选择本地保存目录"),MB_OK);
}
static I CALLBACK on_accept(Events *events,Dialog *dialog) {
    W path[260];
    if(chosen_path(dialog,path,ENDOF(path))) return 0;
    restriction(events,dialog);
    return 1;
}
static I CALLBACK on_navigation(Events *events,Dialog *dialog,Item *item) {
    W path[260];
    if(item_path(item,path,ENDOF(path))) return 0;
    restriction(events,dialog);
    return FOLDER_DENIED;
}
static I CALLBACK on_change(Events *events,Dialog *dialog) { (void)events; (void)dialog; return 0; }
static I CALLBACK on_conflict(Events *events,Dialog *dialog,Item *item,U *response) {
    (void)events; (void)dialog; (void)item; *response=0; return 0;
}

I choose_local_folder(H owner,S initial,W *out,size_t capacity) {
    if(CoInitializeEx(0,2u|4u)<0) return -1;
    Dialog *dialog=0;
    I outcome=-1;
    static const EventsApi callbacks={
        query_events,retain,drop,on_accept,on_navigation,on_change,on_change,on_conflict,on_change,on_conflict
    };
    Events *events=alloc(sizeof(*events));
    U subscription=0;
    I advised=0;
    if(!events) goto done;
    events->api=&callbacks;
    events->references=1;
    events->owner=owner;
    if(CoCreateInstance(&fileOpen,0,1,&fileDialog,(void**)&dialog)<0 || !dialog) goto done;
    U options=0;
    dialog->api->getOptions(dialog,&options);
    options|=PICK_FOLDERS|FORCE_FILESYSTEM|NO_CHANGE_DIR|PATH_MUST_EXIST|HIDE_RECENT|HIDE_PINNED|
        NO_DEREFERENCE_LINKS|NO_ADD_TO_RECENT;
    if(dialog->api->setOptions(dialog,options)<0 || dialog->api->advise(dialog,events,&subscription)<0) goto done;
    advised=1;
    dialog->api->setTitle(dialog,S_("选择本地保存目录"));
    dialog->api->setOkLabel(dialog,S_("选择文件夹"));

    W verified[260];
    Item *start=0;
    if(normalize_local_dir(initial,verified,ENDOF(verified)))
        SHCreateItemFromParsingName(verified,0,&shellItem,(void**)&start);
    U drives=GetLogicalDrives();
    for(U i=0;i<26;i++) {
        W root[4]={(W)('A'+i),':','\\',0};
        if(!(drives&(1u<<i)) || !local_disk(root)) continue;
        Item *place=0;
        if(SHCreateItemFromParsingName(root,0,&shellItem,(void**)&place)<0 || !place) continue;
        dialog->api->addPlace(dialog,place,0);
        if(start) place->api->release(place);
        else start=place;
    }
    if(start) {
        I opened=dialog->api->setFolder(dialog,start);
        start->api->release(start);
        if(opened>=0) {
            I result=dialog->api->show(dialog,owner);
            if(result==DIALOG_CANCELLED) outcome=0;
            else if(result>=0 && chosen_path(dialog,out,capacity)) outcome=1;
        }
    }
done:
    if(advised) dialog->api->unadvise(dialog,subscription);
    if(dialog) dialog->api->release(dialog);
    if(events) drop(events);
    CoUninitialize();
    return outcome;
}
