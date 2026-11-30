/* SPDX-License-Identifier: GPL-2.0 */
#ifndef __ASM_STACK_POINTER_H
#define __ASM_STACK_POINTER_H

/*
 * how to get the current stack pointer from C
 *
 * Use a static inline instead of a global register variable, which is
 * not supported by clang on AArch64.
 */
static inline unsigned long current_stack_pointer(void)
{
	unsigned long sp;

	asm volatile("mov %0, sp" : "=r" (sp));

	return sp;
}

#endif /* __ASM_STACK_POINTER_H */
