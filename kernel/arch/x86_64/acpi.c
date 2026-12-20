#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
extern void klog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
extern void *mminit_map_phys(uint64_t pa, uint64_t len, int cacheable);
extern void *phys_to_virt(uint64_t pa);
extern int memcmp(const void *a, const void *b, size_t n);
#define MAX_CPUS      16
#define MAX_IOAPICS   8
#define MAX_OVERRIDES 16
#define MAX_TABLES    64
struct rsdp {
    char     signature[8];
    uint8_t  checksum;
    char     oem_id[6];
    uint8_t  revision;
    uint32_t rsdt_addr;
    uint32_t length;            
    uint64_t xsdt_addr;         
    uint8_t  ext_checksum;
    uint8_t  reserved[3];
} __attribute__((packed));
struct sdt_header {
    char     signature[4];
    uint32_t length;
    uint8_t  revision;
    uint8_t  checksum;
    char     oem_id[6];
    char     oem_table_id[8];
    uint32_t oem_revision;
    uint32_t creator_id;
    uint32_t creator_revision;
} __attribute__((packed));
struct madt_hdr {
    struct sdt_header h;
    uint32_t lapic_addr;
    uint32_t flags;
} __attribute__((packed));
struct hpet_table {
    struct sdt_header h;
    uint32_t event_timer_block_id;
    uint8_t  addr_space_id;
    uint8_t  reg_bit_width;
    uint8_t  reg_bit_offset;
    uint8_t  access_size;
    uint64_t address;
    uint8_t  hpet_number;
    uint16_t min_tick;
    uint8_t  page_protection;
} __attribute__((packed));
struct cpu_info    { uint32_t apic_id; bool enabled; };
struct ioapic_info { uint32_t id; uint64_t phys; uint32_t gsi_base; };
struct override_info { uint8_t source; uint32_t gsi; uint16_t flags; };
static uint64_t table_phys[MAX_TABLES];
static uint32_t table_count;
static struct cpu_info cpus[MAX_CPUS];
static uint32_t cpu_count;
static struct ioapic_info ioapics[MAX_IOAPICS];
static uint32_t ioapic_count;
static struct override_info overrides[MAX_OVERRIDES];
static uint32_t override_count;
static uint64_t lapic_phys = 0xFEE00000;
static uint64_t hpet_phys;
static bool acpi_ready;
static bool checksum_ok(const void *p, size_t len)
{
    const uint8_t *b = p;
    uint8_t sum = 0;
    for (size_t i = 0; i < len; i++)
        sum = (uint8_t)(sum + b[i]);
    return sum == 0;
}
static const struct sdt_header *map_table(uint64_t pa)
{
    const struct sdt_header *h = mminit_map_phys(pa, sizeof(*h), 1);
    if (!h)
        return NULL;
    uint32_t len = h->length;
    if (len < sizeof(*h) || len > (16u << 20))
        return NULL;
    return mminit_map_phys(pa, len, 1);
}
static uint64_t scan_for_rsdp(uint64_t start, uint64_t len)
{
    const uint8_t *area = mminit_map_phys(start, len, 1);
    if (!area)
        return 0;
    for (uint64_t off = 0; off + 20 <= len; off += 16) {     
        if (memcmp(area + off, "RSD PTR ", 8) != 0)
            continue;
        const struct rsdp *r = (const struct rsdp *)(area + off);
        if (!checksum_ok(r, 20))
            continue;
        if (r->revision >= 2 && off + r->length <= len && !checksum_ok(r, r->length))
            continue;
        return start + off;
    }
    return 0;
}
static uint64_t find_rsdp(void)
{
    uint16_t ebda_seg = *(const uint16_t *)phys_to_virt(0x40E);
    uint64_t ebda = (uint64_t)ebda_seg << 4;
    if (ebda >= 0x80000 && ebda < 0xA0000) {
        uint64_t r = scan_for_rsdp(ebda, 1024);
        if (r)
            return r;
    }
    return scan_for_rsdp(0xE0000, 0x20000);
}
static void parse_madt(const struct madt_hdr *m)
{
    lapic_phys = m->lapic_addr;
    const uint8_t *p = (const uint8_t *)m + sizeof(*m);
    const uint8_t *end = (const uint8_t *)m + m->h.length;
    while (p + 2 <= end) {
        uint8_t type = p[0];
        uint8_t len = p[1];
        if (len < 2 || p + len > end)
            break;
        switch (type) {
        case 0:                         
            if (len >= 8 && cpu_count < MAX_CPUS) {
                uint32_t flags = *(const uint32_t *)(p + 4);
                cpus[cpu_count].apic_id = p[3];
                cpus[cpu_count].enabled = (flags & 3) != 0;   
                cpu_count++;
            }
            break;
        case 1:                         
            if (len >= 12 && ioapic_count < MAX_IOAPICS) {
                ioapics[ioapic_count].id = p[2];
                ioapics[ioapic_count].phys = *(const uint32_t *)(p + 4);
                ioapics[ioapic_count].gsi_base = *(const uint32_t *)(p + 8);
                ioapic_count++;
            }
            break;
        case 2:                         
            if (len >= 10 && override_count < MAX_OVERRIDES) {
                overrides[override_count].source = p[3];
                overrides[override_count].gsi = *(const uint32_t *)(p + 4);
                overrides[override_count].flags = *(const uint16_t *)(p + 8);
                override_count++;
            }
            break;
        case 5:                         
            if (len >= 12)
                lapic_phys = *(const uint64_t *)(p + 4);
            break;
        default:
            break;
        }
        p += len;
    }
}
const struct sdt_header *acpi_find_table(const char sig[4], unsigned n)
{
    for (uint32_t i = 0; i < table_count; i++) {
        const struct sdt_header *h = mminit_map_phys(table_phys[i], sizeof(*h), 1);
        if (!h || memcmp(h->signature, sig, 4) != 0)
            continue;
        if (n-- > 0)
            continue;
        return map_table(table_phys[i]);
    }
    return NULL;
}
int acpi_init(void)
{
    uint64_t rsdp_pa = find_rsdp();
    if (!rsdp_pa) {
        klog("acpi: RSDP not found\n");
        return -1;
    }
    const struct rsdp *rsdp = mminit_map_phys(rsdp_pa, sizeof(*rsdp), 1);
    bool use_xsdt = rsdp->revision >= 2 && rsdp->xsdt_addr != 0;
    uint64_t root_pa = use_xsdt ? rsdp->xsdt_addr : rsdp->rsdt_addr;
    klog("acpi: RSDP at 0x%lx, revision %u, using %s\n", rsdp_pa, rsdp->revision,
         use_xsdt ? "XSDT" : "RSDT");
    const struct sdt_header *root = map_table(root_pa);
    if (!root || !checksum_ok(root, root->length)) {
        klog("acpi: bad root table\n");
        return -1;
    }
    size_t entry_size = use_xsdt ? 8 : 4;
    size_t entries = (root->length - sizeof(*root)) / entry_size;
    const uint8_t *e = (const uint8_t *)root + sizeof(*root);
    for (size_t i = 0; i < entries && table_count < MAX_TABLES; i++) {
        uint64_t pa = use_xsdt ? *(const uint64_t *)(e + i * 8) : *(const uint32_t *)(e + i * 4);
        if (pa)
            table_phys[table_count++] = pa;
    }
    klog("acpi: %u tables\n", table_count);
    const struct madt_hdr *madt = (const struct madt_hdr *)acpi_find_table("APIC", 0);
    if (madt && checksum_ok(madt, madt->h.length)) {
        parse_madt(madt);
        klog("acpi: MADT: %u CPUs, %u I/O APICs, %u overrides, LAPIC at 0x%lx\n",
             cpu_count, ioapic_count, override_count, lapic_phys);
    } else {
        klog("acpi: no usable MADT, assuming one CPU\n");
    }
    const struct hpet_table *hpet = (const struct hpet_table *)acpi_find_table("HPET", 0);
    if (hpet && checksum_ok(hpet, hpet->h.length) && hpet->addr_space_id == 0) {
        hpet_phys = hpet->address;
        klog("acpi: HPET at 0x%lx\n", hpet_phys);
    }
    acpi_ready = true;
    return 0;
}
uint32_t acpi_madt_cpu_count(void)
{
    return cpu_count;
}
int acpi_madt_cpu(uint32_t i, uint32_t *apic_id)
{
    if (i >= cpu_count)
        return -1;
    if (apic_id)
        *apic_id = cpus[i].apic_id;
    return cpus[i].enabled ? 1 : 0;
}
uint64_t acpi_lapic_phys(void)
{
    return lapic_phys;
}
uint32_t acpi_ioapic_count(void)
{
    return ioapic_count;
}
int acpi_ioapic(uint32_t i, uint32_t *id, uint64_t *phys, uint32_t *gsi_base)
{
    if (i >= ioapic_count)
        return -1;
    if (id)
        *id = ioapics[i].id;
    if (phys)
        *phys = ioapics[i].phys;
    if (gsi_base)
        *gsi_base = ioapics[i].gsi_base;
    return 0;
}
uint32_t acpi_irq_to_gsi(uint8_t irq, uint16_t *flags)
{
    for (uint32_t i = 0; i < override_count; i++) {
        if (overrides[i].source == irq) {
            if (flags)
                *flags = overrides[i].flags;
            return overrides[i].gsi;
        }
    }
    if (flags)
        *flags = 0;
    return irq;
}
uint64_t acpi_hpet_phys(void)
{
    return hpet_phys;
}
bool acpi_present(void)
{
    return acpi_ready;
}
