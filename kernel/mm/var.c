#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define PX_SUCCESS             0
#define PX_INVALID_RANGE      (-2)
#define PX_FAILED_TO_ALLOCATE (-3)
#define PX_ALREADY_EXISTS     (-5)
#define PX_INVALID_ARGUMENTS  (-6)
#define PX_NOT_FOUND          (-4)
#define VAR_READ     (1u << 0)
#define VAR_WRITE    (1u << 1)
#define VAR_EXECUTE  (1u << 2)
#define VAR_COW      (1u << 3)
#define VAR_SHARED   (1u << 4)
#define VAR_ALL      (VAR_READ | VAR_WRITE | VAR_EXECUTE | VAR_COW | VAR_SHARED)
#define PAGE_SIZE    4096ULL
struct kobject;
struct vmb;
extern struct kobject *kobject_get(struct kobject *o);
extern void kobject_put(struct kobject *o);
extern void *kzalloc(size_t size);
extern void kfree(void *ptr);
struct var {
    uint64_t base;
    uint64_t length;
    uint64_t vmb_offset;        
    uint32_t prot;
    struct vmb *vmb;            
    struct var *next;
    struct var *prev;
};
struct var_set {
    struct var *head;
};
static inline uint64_t align_up(uint64_t x, uint64_t a)   { return (x + a - 1) & ~(a - 1); }
static inline uint64_t align_down(uint64_t x, uint64_t a) { return x & ~(a - 1); }
struct var_set *var_set_new(void)
{
    return kzalloc(sizeof(struct var_set));
}
static void var_free(struct var *v)
{
    kobject_put((struct kobject *)v->vmb);
    kfree(v);
}
static void unlink_var(struct var_set *s, struct var *v)
{
    if (v->prev)
        v->prev->next = v->next;
    else
        s->head = v->next;
    if (v->next)
        v->next->prev = v->prev;
    v->next = NULL;
    v->prev = NULL;
}
static void var_set_clear(struct var_set *s)
{
    while (s->head) {
        struct var *v = s->head;
        unlink_var(s, v);
        var_free(v);
    }
}
void var_set_destroy(struct var_set *s)
{
    if (!s)
        return;
    var_set_clear(s);
    kfree(s);
}
static struct var *find_var(struct var_set *s, uint64_t addr)
{
    for (struct var *v = s->head; v; v = v->next) {
        if (addr < v->base)
            return NULL;                    
        if (addr < v->base + v->length)
            return v;
    }
    return NULL;
}
bool var_set_lookup(struct var_set *s, uint64_t addr, uint64_t *base, uint64_t *length,
                    uint32_t *prot, struct vmb **vmb, uint64_t *vmb_offset)
{
    struct var *v = find_var(s, addr);
    if (!v)
        return false;
    if (base)
        *base = v->base;
    if (length)
        *length = v->length;
    if (prot)
        *prot = v->prot;
    if (vmb)
        *vmb = (struct vmb *)kobject_get((struct kobject *)v->vmb);
    if (vmb_offset)
        *vmb_offset = v->vmb_offset;
    return true;
}
bool var_set_covers(struct var_set *s, uint64_t addr, uint64_t length, uint32_t need_prot)
{
    if (length == 0)
        return true;
    uint64_t end = addr + length;
    if (end < addr)
        return false;
    while (addr < end) {
        struct var *v = find_var(s, addr);
        if (!v || (v->prot & need_prot) != need_prot)
            return false;
        addr = v->base + v->length;
    }
    return true;
}
int32_t var_set_insert(struct var_set *s, uint64_t addr, uint64_t length, uint32_t prot,
                       struct vmb *vmb, uint64_t vmb_offset)
{
    uint64_t base = align_down(addr, PAGE_SIZE);
    uint64_t len = align_up(length, PAGE_SIZE);
    uint64_t end = base + len;
    if (len == 0 || end < base)
        return PX_INVALID_ARGUMENTS;
    struct var *prev = NULL;
    struct var *next = s->head;
    while (next && next->base < base) {
        prev = next;
        next = next->next;
    }
    if (prev && prev->base + prev->length > base)
        return PX_INVALID_RANGE;
    if (next && next->base < end)
        return PX_ALREADY_EXISTS;
    struct var *v = kzalloc(sizeof(*v));
    if (!v)
        return PX_FAILED_TO_ALLOCATE;
    v->base = base;
    v->length = len;
    v->vmb_offset = vmb_offset;
    v->prot = prot;
    v->vmb = (struct vmb *)kobject_get((struct kobject *)vmb);
    v->prev = prev;
    v->next = next;
    if (prev)
        prev->next = v;
    else
        s->head = v;
    if (next)
        next->prev = v;
    return PX_SUCCESS;
}
static struct var *var_split(struct var *v, uint64_t at)
{
    struct var *r = kzalloc(sizeof(*r));
    if (!r)
        return NULL;
    r->base = at;
    r->length = v->base + v->length - at;
    r->vmb_offset = v->vmb_offset + (at - v->base);
    r->prot = v->prot;
    r->vmb = (struct vmb *)kobject_get((struct kobject *)v->vmb);
    v->length = at - v->base;
    r->prev = v;
    r->next = v->next;
    if (v->next)
        v->next->prev = r;
    v->next = r;
    return r;
}
static int32_t isolate(struct var_set *s, uint64_t addr, uint64_t length, struct var **window)
{
    addr = align_down(addr, PAGE_SIZE);
    length = align_up(length, PAGE_SIZE);
    uint64_t end = addr + length;
    struct var *v = find_var(s, addr);
    if (!v)
        return PX_NOT_FOUND;
    if (length == 0 || end < addr)
        return PX_INVALID_ARGUMENTS;
    if (end > v->base + v->length)
        return PX_INVALID_RANGE;
    if (v->base < addr) {
        v = var_split(v, addr);
        if (!v)
            return PX_FAILED_TO_ALLOCATE;
    }
    if (end < v->base + v->length) {
        if (!var_split(v, end))
            return PX_FAILED_TO_ALLOCATE;
    }
    *window = v;
    return PX_SUCCESS;
}
int32_t var_set_remove(struct var_set *s, uint64_t addr, uint64_t length)
{
    struct var *w;
    int32_t status = isolate(s, addr, length, &w);
    if (status != PX_SUCCESS)
        return status;
    unlink_var(s, w);
    var_free(w);
    return PX_SUCCESS;
}
int32_t var_set_remap(struct var_set *s, uint64_t addr, uint64_t length, uint32_t prot)
{
    struct var *w;
    int32_t status = isolate(s, addr, length, &w);
    if (status != PX_SUCCESS)
        return status;
    w->prot = prot;
    return PX_SUCCESS;
}
int32_t var_set_clone(struct var_set *to, struct var_set *from)
{
    var_set_clear(to);
    struct var *tail = NULL;
    for (struct var *v = from->head; v; v = v->next) {
        if (!(v->prot & VAR_SHARED) && (v->prot & VAR_WRITE))
            v->prot |= VAR_COW;
        struct var *c = kzalloc(sizeof(*c));
        if (!c) {
            var_set_clear(to);
            return PX_FAILED_TO_ALLOCATE;
        }
        c->base = v->base;
        c->length = v->length;
        c->vmb_offset = v->vmb_offset;
        c->prot = v->prot;
        c->vmb = (struct vmb *)kobject_get((struct kobject *)v->vmb);
        c->prev = tail;
        if (tail)
            tail->next = c;
        else
            to->head = c;
        tail = c;
    }
    return PX_SUCCESS;
}
int32_t var_prot_from_arg(uint64_t r, uint32_t *out)
{
    if (r > 0x7FFFFFFFULL)
        return PX_INVALID_ARGUMENTS;
    if ((uint32_t)r & ~VAR_ALL)
        return PX_INVALID_ARGUMENTS;
    *out = (uint32_t)r;
    return PX_SUCCESS;
}
