/*
* Copyright (c) 2006(2025) Renesas Electronics Corporation and/or its affiliates
*
* SPDX-License-Identifier: BSD-3-Clause
*/
/***********************************************************************/
/*                                                                     */
/*  FILE        :Main.c or Main.cpp                                    */
/*  DESCRIPTION :Main Program                                          */
/*  CPU TYPE    :                                                      */
/*                                                                     */
/*  History     : 1.00  (2006-10-31)                                   */
/*              : 1.00A (2025-04-11)                                   */
/*                                                                     */
/*  NOTE:THIS IS A TYPICAL EXAMPLE.                                    */
/*                                                                     */
/***********************************************************************/
//#include "typedefine.h"
#ifdef __cplusplus
//#include <ios>                        // Remove the comment when you use ios
//_SINT ios_base::Init::init_cnt;       // Remove the comment when you use ios
#endif
#include "r_smc_entry.h"
#include "r_flash_rx_if.h"
#include "r_flash_rx_config.h"

void main(void);

uint8_t ID[16];


void read_and_print_ID(void)
{
    ID[0]  = OFSM.OSIS.BIT.ID1;
    ID[1]  = OFSM.OSIS.BIT.ID2;
    ID[2]  = OFSM.OSIS.BIT.ID3;
    ID[3]  = OFSM.OSIS.BIT.ID4;
    ID[4]  = OFSM.OSIS.BIT.ID5;
    ID[5]  = OFSM.OSIS.BIT.ID6;
    ID[6]  = OFSM.OSIS.BIT.ID7;
    ID[7]  = OFSM.OSIS.BIT.ID8;
    ID[8]  = OFSM.OSIS.BIT.ID9;
    ID[9]  = OFSM.OSIS.BIT.ID10;
    ID[10] = OFSM.OSIS.BIT.ID11;
    ID[11] = OFSM.OSIS.BIT.ID12;
    ID[12] = OFSM.OSIS.BIT.ID13;
    ID[13] = OFSM.OSIS.BIT.ID14;
    ID[14] = OFSM.OSIS.BIT.ID15;
    ID[15] = OFSM.OSIS.BIT.ID16;

    printf("IDCODE: ");
    for (int i = 0; i < 16; i++)
    {
        printf("0x%02X ", ID[i]);
    }
    printf("\n");
}

void main(void)
{
	    flash_err_t err;
	    uint32_t    i;
	    /* Open driver */
	    err = R_FLASH_Open();
	    if (err != FLASH_SUCCESS)
	    while(1)
	    {
	    		i++;
	    }
	    clrpsw_i();
	    flash_write_osis_reg();
	    setpsw_i();
	   
	    read_and_print_ID();
	    
	    clrpsw_i();
	    flash_write_osis_reg_reset();
	    setpsw_i();
	    
	    read_and_print_ID();


	    
	    	    while(1)
	    {
	        i++;        // do nothing infinite loop
	    }
	    
}
