/****************************************************************************
 *
 *   Copyright (C) 2017 PX4 Development Team. All rights reserved.
 *   Author: @author Peter van der Perk <peter.vanderperk@nxp.com>
 *                   David Sidrane <david_s5@nscdg.com>
 *
 *   Copyright 2026 NXP
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in
 *    the documentation and/or other materials provided with the
 *    distribution.
 * 3. Neither the name PX4 nor the names of its contributors may be
 *    used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS
 * FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE
 * COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING,
 * BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS
 * OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED
 * AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN
 * ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 *
 ****************************************************************************/

/**
 * @file board_reset.cpp
 * Implementation of kinetis based Board RESET API
 */

#include <px4_platform_common/px4_config.h>
#include <px4_platform_common/shutdown.h>
#include <errno.h>
#include <nuttx/board.h>
#include <imx9_scmi.h>

#ifdef CONFIG_BOARDCTL_RESET

/*
 * Application vector table (m_interrupts); the app is
 * entered directly, skipping MCUboot.
 */
extern uint32_t __VECTOR_TABLE[];
#define IMX95_M7_RESET_VECTOR (uint32_t)__VECTOR_TABLE

static int board_functional_reset()
{
	/*
	 * The M7 runs as its own Logical Machine (LM) under the i.MX9 System
	 * Manager (SM). A forceful COLD_RESET is scoped by the SM to the
	 * caller's own LM, which makes the SM stop and reboot the M7
	 * (re-running its boot/MCUboot chain) without disturbing the
	 * A55/Linux LM. A plain Cortex-M SYSRESETREQ would not re-run that
	 * boot chain.
	 */

	/*
	 * A COLD_RESET resets the M7 reset vector to its default 0x0 (ITCM).
	 * That is wrong once the M7 has run: ITCM held MCUboot only at the
	 * initial SM cold boot and is repurposed as SRAM afterwards, so there
	 * is no MCUboot to re-validate/chainload and 0x0 holds stale data.
	 * Program the reset vector to the application vector table in FlexSPI
	 * NOR (AHB alias) via the SCMI CPU protocol so the M7 re-boots directly
	 * into the app. The CPU protocol lets a CPU set its own reset vector
	 * (EXCLUSIVE perm on its own CPU); the LMM protocol cannot self-target.
	 * Set both the boot and start vectors so whichever the SM uses on the
	 * COLD_RESET boot points at the app.
	 */

	int ret = imx9_scmi_cpuresetvectorset(SM_PLATFORM_A2P,
					      SM_PLATFORM_CPU_M7_CPUID,
					      SCMI_CPU_VEC_FLAG_BOOT |
					      SCMI_CPU_VEC_FLAG_START,
					      IMX95_M7_RESET_VECTOR);
	if (ret != 0) {
		/* Do not reset blind if the vector could not be set. */
		return ret;
	}

	return imx9_scmi_syspowerstateset(SM_PLATFORM_A2P,
					  SCMI_SYS_FLAG_FORCEFUL,
					  SCMI_SYS_STATE_COLD_RESET);
}

/****************************************************************************
 * Name: board_reset
 *
 * Description:
 *   Reset board.  Support for this function is required by board-level
 *   logic if CONFIG_BOARDCTL_RESET is selected.
 *
 * Input Parameters:
 *   status - Status information provided with the reset event.  This
 *            meaning of this status information is board-specific.  If not
 *            used by a board, the value zero may be provided in calls to
 *            board_reset().
 *
 * Returned Value:
 *   If this function returns, then it was not possible to power-off the
 *   board due to some constraints.  The return value int this case is a
 *   board-specific reason for the failure to shutdown.
 *
 ****************************************************************************/

int board_reset(int status)
{
	board_functional_reset();

#if defined(BOARD_HAS_ON_RESET)
	board_on_reset(status);
#endif

	/* Ensure completion of memory accesses */

	__asm volatile("dsb");

	/* Wait for the reset */

	for (; ;);

	return 0;
}

#endif /* CONFIG_BOARDCTL_RESET */
