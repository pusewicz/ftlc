// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

//@section-cr mach-o/dyld.h mach/mach_time.h sys/sysctl.h crt_externs.h mach/mach.h mach/mach_init.h mach/task.h mach/vm_map.h mach/semaphore.h mach/mach_error.h malloc/malloc.h os/lock.h sys/event.h libkern/OSCacheControl.h libproc.h CommonCrypto/CommonRandom.h CommonCrypto/CommonCryptoError.h mm_malloc.h
#if defined(__APPLE__)
typedef int kern_return_t;
typedef struct mach_timebase_info { unsigned numer, denom; } mach_timebase_info_data_t;
int _NSGetExecutablePath(char* buf, unsigned* n);
unsigned long mach_absolute_time(void);
int __darwin_mach_timebase_info(void* info);
int mach_timebase_info(struct mach_timebase_info* info) { return __darwin_mach_timebase_info(info); }
int sysctlbyname(const char* name, void* old, unsigned long* n, void* v, unsigned long vn);
char*** _NSGetEnviron(void) { return &environ; }
int* _NSGetArgc(void);
char*** _NSGetArgv(void);
int sysctl(int* mib, unsigned words, void* old, unsigned long* n, void* v, unsigned long vn);
struct extern_proc { char __p0[32]; int p_flag; char p_stat; int p_pid; char __p1[199], p_comm[17], __p2[36]; };
struct eproc { char __e0[264]; int e_ppid; char __e1[84]; };
struct kinfo_proc { struct extern_proc kp_proc; struct eproc kp_eproc; };
struct proc_regioninfo {
  unsigned pri_protection, pri_max_protection, pri_inheritance, pri_flags;
  unsigned long pri_offset;
  unsigned pri_behavior, pri_user_wired_count, pri_user_tag, pri_pages_resident, pri_pages_shared_now_private,
      pri_pages_swapped_out, pri_pages_dirtied, pri_ref_count, pri_shadow_depth, pri_share_mode, pri_private_pages_resident,
      pri_shared_pages_resident, pri_obj_id, pri_depth;
  unsigned long pri_address, pri_size;
};
int __darwin_proc_pidinfo(int pid, int what, unsigned long arg, void* b, int n);
int __darwin_proc_pidpath(int pid, void* b, unsigned n);
int proc_pidinfo(int pid, int what, unsigned long arg, void* b, int n) { return __darwin_proc_pidinfo(pid, what, arg, b, n); }
int proc_pidpath(int pid, void* b, unsigned n) { return __darwin_proc_pidpath(pid, b, n); }
typedef int CCRNGStatus, CCCryptorStatus;
CCRNGStatus CCRandomGenerateBytes(void* b, unsigned long n) { arc4random_buf(b, n); return 0; }
typedef unsigned mach_port_t, mach_port_name_t, task_t, task_name_t, thread_t, thread_act_t, semaphore_t, natural_t;
typedef unsigned mach_msg_type_number_t, task_flavor_t;
typedef int integer_t, policy_t, *task_info_t;
typedef unsigned* thread_act_array_t;
typedef unsigned long vm_address_t, vm_size_t, vm_offset_t, mach_vm_address_t, mach_vm_size_t;
typedef struct { unsigned tv_sec; int tv_nsec; } mach_timespec_t;
typedef struct { int seconds, microseconds; } time_value_t;
typedef struct mach_task_basic_info {
  mach_vm_size_t virtual_size, resident_size, resident_size_max;
  time_value_t user_time, system_time;
  policy_t policy;
  integer_t suspend_count;
} mach_task_basic_info_data_t;
typedef struct task_basic_info {
  __ftl_packed integer_t suspend_count;
  vm_size_t virtual_size, resident_size;
  time_value_t user_time, system_time;
  policy_t policy;
} task_basic_info_data_t;
mach_port_t __darwin_mach_task_self(void);
kern_return_t __darwin_task_info(task_t t, task_flavor_t what, task_info_t info, mach_msg_type_number_t* n);
kern_return_t __darwin_task_threads(task_t t, thread_act_array_t* list, mach_msg_type_number_t* n);
kern_return_t __darwin_vm_deallocate(task_t t, vm_address_t a, vm_size_t n);
kern_return_t __darwin_semaphore_create(task_t t, semaphore_t* s, int policy, int value);
kern_return_t __darwin_semaphore_destroy(task_t t, semaphore_t s);
kern_return_t __darwin_semaphore_signal(semaphore_t s);
kern_return_t __darwin_semaphore_signal_all(semaphore_t s);
kern_return_t __darwin_semaphore_wait(semaphore_t s);
kern_return_t __darwin_semaphore_timedwait(semaphore_t s, unsigned long wait);
char* __darwin_mach_error_string(kern_return_t e);
kern_return_t __darwin_task_for_pid(task_t t, int pid, task_t* of);
mach_port_t mach_task_self(void) { return __darwin_mach_task_self(); }
mach_port_t current_task(void) { return __darwin_mach_task_self(); }
kern_return_t task_info(task_t t, task_flavor_t what, task_info_t info, mach_msg_type_number_t* n) { return __darwin_task_info(t, what, info, n); }
kern_return_t task_for_pid(task_t t, int pid, task_t* of) { return __darwin_task_for_pid(t, pid, of); }
kern_return_t task_threads(task_t t, thread_act_array_t* list, mach_msg_type_number_t* n) { return __darwin_task_threads(t, list, n); }
kern_return_t vm_deallocate(task_t t, vm_address_t a, vm_size_t n) { return __darwin_vm_deallocate(t, a, n); }
kern_return_t semaphore_create(task_t t, semaphore_t* s, int policy, int value) { return __darwin_semaphore_create(t, s, policy, value); }
kern_return_t semaphore_destroy(task_t t, semaphore_t s) { return __darwin_semaphore_destroy(t, s); }
kern_return_t semaphore_signal(semaphore_t s) { return __darwin_semaphore_signal(s); }
kern_return_t semaphore_signal_all(semaphore_t s) { return __darwin_semaphore_signal_all(s); }
kern_return_t semaphore_wait(semaphore_t s) { return __darwin_semaphore_wait(s); }
kern_return_t semaphore_timedwait(semaphore_t s, mach_timespec_t wait) {
  return __darwin_semaphore_timedwait(s, (unsigned long)(unsigned)wait.tv_nsec << 32 | wait.tv_sec);
}
char* mach_error_string(kern_return_t e) { return __darwin_mach_error_string(e); }
typedef struct _malloc_zone_t {
  void *reserved1, *reserved2;
  unsigned long (*size)(struct _malloc_zone_t* zone, const void* p);
  void* (*malloc)(struct _malloc_zone_t* zone, unsigned long n);
  void* (*calloc)(struct _malloc_zone_t* zone, unsigned long k, unsigned long n);
  void* (*valloc)(struct _malloc_zone_t* zone, unsigned long n);
  void (*free)(struct _malloc_zone_t* zone, void* p);
  void* (*realloc)(struct _malloc_zone_t* zone, void* p, unsigned long n);
  void (*destroy)(struct _malloc_zone_t* zone);
  const char* zone_name;
} malloc_zone_t;
unsigned long malloc_size(const void* p) { return malloc_usable_size((void*)p); }
unsigned long malloc_good_size(unsigned long n) { return (n + 15) & ~15UL; }
unsigned long __ftl_zone_size(malloc_zone_t* zone, const void* p) { return malloc_usable_size((void*)p); }
void* malloc_zone_malloc(malloc_zone_t* zone, unsigned long n) { return malloc(n); }
void* malloc_zone_calloc(malloc_zone_t* zone, unsigned long k, unsigned long n) { return calloc(k, n); }
void* malloc_zone_valloc(malloc_zone_t* zone, unsigned long n) { return memalign(16384, n); }
void* malloc_zone_memalign(malloc_zone_t* zone, unsigned long a, unsigned long n) { return memalign(a, n); }
void* malloc_zone_realloc(malloc_zone_t* zone, void* p, unsigned long n) { return realloc(p, n); }
void malloc_zone_free(malloc_zone_t* zone, void* p) { free(p); }
void malloc_destroy_zone(malloc_zone_t* zone) {}
void malloc_set_zone_name(malloc_zone_t* zone, const char* name) {}
malloc_zone_t* malloc_default_zone(void) {
  static malloc_zone_t zone = {0, 0, __ftl_zone_size, malloc_zone_malloc, malloc_zone_calloc, malloc_zone_valloc,
                               malloc_zone_free, malloc_zone_realloc, malloc_destroy_zone, "FTLC"};
  return &zone;
}
malloc_zone_t* malloc_create_zone(unsigned long start, unsigned flags) { return malloc_default_zone(); }
void* _mm_malloc(unsigned long n, unsigned long align) { return memalign(align, n); }
void _mm_free(void* p) { free(p); }
typedef struct os_unfair_lock_s { unsigned _os_unfair_lock_opaque; } os_unfair_lock, *os_unfair_lock_t;
void __darwin_os_unfair_lock_lock(void* l);
void __darwin_os_unfair_lock_unlock(void* l);
int __darwin_os_unfair_lock_trylock(void* l);
void os_unfair_lock_lock(os_unfair_lock_t l) { __darwin_os_unfair_lock_lock(l); }
void os_unfair_lock_unlock(os_unfair_lock_t l) { __darwin_os_unfair_lock_unlock(l); }
_Bool os_unfair_lock_trylock(os_unfair_lock_t l) { return __darwin_os_unfair_lock_trylock(l) & 1; }
void __darwin_sys_icache_invalidate(void* p, unsigned long n);
void sys_icache_invalidate(void* p, unsigned long n) { __darwin_sys_icache_invalidate(p, n); }
struct kevent { unsigned long ident; short filter; unsigned short flags; unsigned fflags; long data; void* udata; };
int kqueue(void);
int __ftl_mac_kevent(int kq, const void* in, int n, void* out, int room, const void* wait);
int kevent(int kq, const struct kevent* in, int n, struct kevent* out, int room, const struct timespec* wait) {
  return __ftl_mac_kevent(kq, in, n, out, room, wait);
}
#endif
//@section-cr objc/objc.h objc/runtime.h objc/message.h
#if defined(__APPLE__)
typedef struct objc_class* Class;
struct objc_object { Class isa; };
typedef struct objc_object* id;
typedef struct objc_object Protocol;
typedef struct objc_selector* SEL;
typedef void (*IMP)(void);
typedef _Bool BOOL;
typedef struct objc_method* Method;
typedef struct objc_ivar* Ivar;
typedef struct objc_category* Category;
typedef struct objc_property* objc_property_t;
struct objc_method_description { SEL name; char* types; };
typedef struct { const char* name; const char* value; } objc_property_attribute_t;
struct objc_super { id receiver; Class super_class; };
typedef unsigned long objc_AssociationPolicy;
enum {
  OBJC_ASSOCIATION_ASSIGN = 0, OBJC_ASSOCIATION_RETAIN_NONATOMIC = 1, OBJC_ASSOCIATION_COPY_NONATOMIC = 3,
  OBJC_ASSOCIATION_RETAIN = 01401, OBJC_ASSOCIATION_COPY = 01403
};
void objc_msgSend(void);
void objc_msgSendSuper(void);
void method_invoke(void);
void _objc_msgForward(void);
const char* sel_getName(SEL sel);
SEL sel_registerName(const char* str);
SEL sel_getUid(const char* str);
BOOL sel_isMapped(SEL sel);
BOOL sel_isEqual(SEL lhs, SEL rhs);
const char* object_getClassName(id obj);
void* object_getIndexedIvars(id obj);
id object_copy(id obj, unsigned long size);
id object_dispose(id obj);
Class object_getClass(id obj);
Class object_setClass(id obj, Class cls);
BOOL object_isClass(id obj);
id object_getIvar(id obj, Ivar ivar);
void object_setIvar(id obj, Ivar ivar, id value);
void object_setIvarWithStrongDefault(id obj, Ivar ivar, id value);
Ivar object_setInstanceVariable(id obj, const char* name, void* value);
Ivar object_setInstanceVariableWithStrongDefault(id obj, const char* name, void* value);
Ivar object_getInstanceVariable(id obj, const char* name, void** outValue);
Class objc_getClass(const char* name);
Class objc_getMetaClass(const char* name);
Class objc_lookUpClass(const char* name);
Class objc_getRequiredClass(const char* name);
int objc_getClassList(Class* buffer, int bufferCount);
Class* objc_copyClassList(unsigned* outCount);
const char* class_getName(Class cls);
BOOL class_isMetaClass(Class cls);
Class class_getSuperclass(Class cls);
int class_getVersion(Class cls);
void class_setVersion(Class cls, int version);
unsigned long class_getInstanceSize(Class cls);
Ivar class_getInstanceVariable(Class cls, const char* name);
Ivar class_getClassVariable(Class cls, const char* name);
Ivar* class_copyIvarList(Class cls, unsigned* outCount);
Method class_getInstanceMethod(Class cls, SEL name);
Method class_getClassMethod(Class cls, SEL name);
IMP class_getMethodImplementation(Class cls, SEL name);
BOOL class_respondsToSelector(Class cls, SEL sel);
Method* class_copyMethodList(Class cls, unsigned* outCount);
BOOL class_conformsToProtocol(Class cls, Protocol* protocol);
Protocol** class_copyProtocolList(Class cls, unsigned* outCount);
objc_property_t class_getProperty(Class cls, const char* name);
objc_property_t* class_copyPropertyList(Class cls, unsigned* outCount);
const unsigned char* class_getIvarLayout(Class cls);
const unsigned char* class_getWeakIvarLayout(Class cls);
BOOL class_addMethod(Class cls, SEL name, IMP imp, const char* types);
IMP class_replaceMethod(Class cls, SEL name, IMP imp, const char* types);
BOOL class_addIvar(Class cls, const char* name, unsigned long size, unsigned char alignment, const char* types);
BOOL class_addProtocol(Class cls, Protocol* protocol);
BOOL class_addProperty(Class cls, const char* name, const objc_property_attribute_t* attributes, unsigned attributeCount);
void class_replaceProperty(Class cls, const char* name, const objc_property_attribute_t* attributes,
                           unsigned attributeCount);
void class_setIvarLayout(Class cls, const unsigned char* layout);
void class_setWeakIvarLayout(Class cls, const unsigned char* layout);
const char* class_getImageName(Class cls);
id class_createInstance(Class cls, unsigned long extraBytes);
id objc_constructInstance(Class cls, void* bytes);
void* objc_destructInstance(id obj);
Class objc_allocateClassPair(Class superclass, const char* name, unsigned long extraBytes);
void objc_registerClassPair(Class cls);
Class objc_duplicateClass(Class original, const char* name, unsigned long extraBytes);
void objc_disposeClassPair(Class cls);
SEL method_getName(Method m);
IMP method_getImplementation(Method m);
const char* method_getTypeEncoding(Method m);
unsigned method_getNumberOfArguments(Method m);
char* method_copyReturnType(Method m);
char* method_copyArgumentType(Method m, unsigned index);
void method_getReturnType(Method m, char* dst, unsigned long dst_len);
void method_getArgumentType(Method m, unsigned index, char* dst, unsigned long dst_len);
struct objc_method_description* method_getDescription(Method m);
IMP method_setImplementation(Method m, IMP imp);
void method_exchangeImplementations(Method m1, Method m2);
const char* ivar_getName(Ivar v);
const char* ivar_getTypeEncoding(Ivar v);
long ivar_getOffset(Ivar v);
const char* property_getName(objc_property_t property);
const char* property_getAttributes(objc_property_t property);
objc_property_attribute_t* property_copyAttributeList(objc_property_t property, unsigned* outCount);
char* property_copyAttributeValue(objc_property_t property, const char* attributeName);
Protocol* objc_getProtocol(const char* name);
Protocol** objc_copyProtocolList(unsigned* outCount);
BOOL protocol_conformsToProtocol(Protocol* proto, Protocol* other);
BOOL protocol_isEqual(Protocol* proto, Protocol* other);
const char* protocol_getName(Protocol* proto);
struct objc_method_description protocol_getMethodDescription(Protocol* proto, SEL aSel, BOOL isRequiredMethod,
                                                             BOOL isInstanceMethod);
struct objc_method_description* protocol_copyMethodDescriptionList(Protocol* proto, BOOL isRequiredMethod,
                                                                   BOOL isInstanceMethod, unsigned* outCount);
objc_property_t protocol_getProperty(Protocol* proto, const char* name, BOOL isRequiredProperty, BOOL isInstanceProperty);
objc_property_t* protocol_copyPropertyList(Protocol* proto, unsigned* outCount);
objc_property_t* protocol_copyPropertyList2(Protocol* proto, unsigned* outCount, BOOL isRequiredProperty,
                                            BOOL isInstanceProperty);
Protocol** protocol_copyProtocolList(Protocol* proto, unsigned* outCount);
Protocol* objc_allocateProtocol(const char* name);
void objc_registerProtocol(Protocol* proto);
void protocol_addMethodDescription(Protocol* proto, SEL name, const char* types, BOOL isRequiredMethod,
                                   BOOL isInstanceMethod);
void protocol_addProtocol(Protocol* proto, Protocol* addition);
void protocol_addProperty(Protocol* proto, const char* name, const objc_property_attribute_t* attributes,
                          unsigned attributeCount, BOOL isRequiredProperty, BOOL isInstanceProperty);
const char** objc_copyImageNames(unsigned* outCount);
const char** objc_copyClassNamesForImage(const char* image, unsigned* outCount);
void objc_enumerationMutation(id obj);
void objc_setEnumerationMutationHandler(void (*handler)(id));
void objc_setForwardHandler(void* fwd, void* fwd_stret);
IMP imp_implementationWithBlock(id block);
id imp_getBlock(IMP anImp);
BOOL imp_removeBlock(IMP anImp);
id objc_loadWeak(id* location);
id objc_storeWeak(id* location, id obj);
void objc_setAssociatedObject(id object, const void* key, id value, objc_AssociationPolicy policy);
id objc_getAssociatedObject(id object, const void* key);
void objc_removeAssociatedObjects(id object);
#endif
