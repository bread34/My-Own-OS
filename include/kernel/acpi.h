#ifndef KERNEL_ACPI_H
#define KERNEL_ACPI_H
#include <kernel/types.h>
struct sdt_header;
int      acpi_init(void);
bool     acpi_present(void);
const struct sdt_header *acpi_find_table(const char *sig, unsigned int n);
uint32_t acpi_madt_cpu_count(void);
int      acpi_madt_cpu(uint32_t i, uint32_t *apic_id);   
uint64_t acpi_lapic_phys(void);
uint32_t acpi_ioapic_count(void);
int      acpi_ioapic(uint32_t i, uint32_t *id, uint64_t *phys, uint32_t *gsi_base);
uint32_t acpi_irq_to_gsi(uint8_t irq, uint16_t *flags);
uint64_t acpi_hpet_phys(void);
#endif 
