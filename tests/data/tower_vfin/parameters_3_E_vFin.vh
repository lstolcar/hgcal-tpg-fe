//values for S1 board 3
// v4 (12.11.2026): copy of _v3 for design v6 (PTTs_stage1_E_v6), so that design v5 (_v3) and v6 (_v4)
//                  can be tried with different parameter values
// vFin (11/2026): for PTTs_stage1_E_vFin; MSs are trimmed with 4 extra fractional bits (x16 scale), see below;
//                 parameter names: MAX_INT_BITS_E -> NUM_DECODED_INT_BITS_E, OUT_MSB_E -> OUT_IGNORE_MSB_E (number of ignored MSBs)
//
// !!! CHOOSE NUM_TRIM_BITS_E, TOTAL_SUM_BITS_E, IN_IGNORE_MSB_E AND OUT_IGNORE_MSB_E CAREFULLY !!!
// - NUM_DECODED_INT_BITS_E: width of the decoded integer (5e3m -> int). Keep 27: float_5e3m_to_int (vFin) gives all ones
//   for exponents whose decoded value would have more than 27 bits.
// - NUM_TRIM_BITS_E: integer bits per MS that go into summation (plus 4 fractional bits, added in the code).
//   Window of the decoded integer: IN_IGNORE_MSB_E MSBs are ignored, the next NUM_TRIM_BITS_E+4 bits
//   [NUM_DECODED_INT_BITS_E-1-IN_IGNORE_MSB_E -: NUM_TRIM_BITS_E+4] are kept and rounded with the next lower bit;
//   if there are not enough decoded bits below it, zeros are appended (no error).
// - IN_IGNORE_MSB_E: 0 <= IN_IGNORE_MSB_E <= NUM_DECODED_INT_BITS_E-NUM_TRIM_BITS_E; MSs with any ignored MSB = 1 are
//   saturated to NUM_TRIM_BITS_E+4 ones. A wrong value stops elaboration (ERROR_trim_sat_round_IGNORE_MSB_out_of_range).
// - TOTAL_SUM_BITS_E = NUM_TRIM_BITS_E + ceil(log2(largest sum of coefficients of one output, in units of 16/16)).
//   Every term k/16*MS is <= MS (sixteenths_withMul: (MS*k)>>4, never above the exact value), so e.g. a sum of
//   coefficients <= 2 (32/16) needs +1 bit, <= 8 needs +3 bits, <= 16 needs +4 bits.
//   (Worst case, all coefficients 16/16: + ceil(log2(number of MSs that contribute to one output)).)
//   A TOO SMALL TOTAL_SUM_BITS_E IS NOT DETECTED: the sum silently wraps around (no saturation)!
//   It must be checked again for every new mapping (CE_E_*.vh).
// - OUT_IGNORE_MSB_E: the final sum has TOTAL_SUM_BITS_E+4 bits ([TOTAL_SUM_BITS_E+3 : 0], the 4 LSBs are sixteenths);
//   its OUT_IGNORE_MSB_E MSBs are ignored, the next 19 bits [TOTAL_SUM_BITS_E+3-OUT_IGNORE_MSB_E -: 19] are rounded with the
//   next lower bit and encoded in 4e4m; if any ignored MSB is 1, the sum is saturated to 19 ones (= 8'hFF).
//   0 <= OUT_IGNORE_MSB_E <= TOTAL_SUM_BITS_E+4-19 (otherwise elaboration stops).
// - THE OUTPUT SCALE DEPENDS ON THE PARAMETERS: the LSB of the encoded value is 2^(TOTAL_SUM_BITS_E-15-OUT_IGNORE_MSB_E)/16
//   of the LSB of the trimmed MS, and the LSB of the trimmed MS is 2^(NUM_DECODED_INT_BITS_E-IN_IGNORE_MSB_E-NUM_TRIM_BITS_E)
//   of the decoded integer. Whoever reads the 4e4m outputs (PackerTMux, Stage 2) must know the values used.
//   With the values below: input bits [26:9] (integer) + [8:5] (sixteenths), rounding with bit 4; final sum 23 bits;
//   encoded bits [22:4] = integer part of the sum, rounded with bit 3 (1/2); output LSB = 2^9 of the decoded integer.
parameter 
NUM_DOUBLESTREAMS_IN_E = 120,
//NUM_OUTPUTS_E = 480,
NUM_OUTPUTS_E = 600,
IN_DLY_E = 3,		// number of input registers in unpacker_PTTs_doubleStreamIF_E (>=1); keep equal to IN_DLY_H so H and E stay aligned
// modif 11/2026 (v3): output delay chain in PTTs_stage1_E_v5
OUT_DLY_E = 2,		// number of output delay registers after out_E_mc, towards PackerTMux (>=0, 0 = no chain);
					// keep equal to OUT_DLY_H so H and E stay aligned; every stage adds 1 clk320 cycle of latency
NUM_DECODED_INT_BITS_E = 27,	// width of the decoded integer (5e3m -> int), before trimming (vFin: was MAX_INT_BITS_E)
// modif 11/2026 (v2): MSs are trimmed to 14 bits (like the STCs in the H part), saturation and rounding at input and output
NUM_TRIM_BITS_E = 18,		// number of integer bits per MS that go into summation (vFin: + 4 fractional bits, added in the code)
TOTAL_SUM_BITS_E = 18+1,	// vFin: +1, the largest sum of coefficients of one output in CE_E_dummy_20x30_241217.vh is 22/16 (1.375) <= 2
IN_IGNORE_MSB_E = 0,		// number of MSBs of the decoded 27-bit integer that are ignored (0..NUM_DECODED_INT_BITS_E-NUM_TRIM_BITS_E);
							// bits [26-IN_IGNORE_MSB_E -: NUM_TRIM_BITS_E+4] are kept and rounded with the next lower bit,
							// if any ignored MSB is 1, the MS is saturated to NUM_TRIM_BITS_E+4 ones
OUT_IGNORE_MSB_E = 0		// number of ignored MSBs of the final sum (18+1+4 = 23 bits, [22:0]), 0..TOTAL_SUM_BITS_E+4-19 (0..4);
							// bits [22-OUT_IGNORE_MSB_E -: 19] are encoded, rounded with the next lower bit,
							// if any ignored MSB is 1, the sum is saturated to 19 ones (= 8'hFF)
							// (vFin: was OUT_MSB_E = 22, the same bits [22:4])
// TOTAL_SUM_BITS_E should be NUM_TRIM_BITS_E + *number of additional bits created by summation
// ie. if there are at most 5-8 MSs that are being summed up to form a trigger tower, in that case
// TOTAL_SUM_BITS_E = NUM_TRIM_BITS_E + 3
// if there is a trigger tower created from 9-16 MSs
// TOTAL_SUM_BITS_E = NUM_TRIM_BITS_E + 4
// if there is a trigger tower created from 17-32 MSs
// TOTAL_SUM_BITS_E = NUM_TRIM_BITS_E + 5
// and so on...
//MAX_INT_BITS_OUT_E = 34
