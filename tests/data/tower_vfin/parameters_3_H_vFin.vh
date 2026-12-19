//values for S1 board 3
// v4 (12.11.2026): copy of _v3 for design v6 (PTTs_stage1_H_v10), so that design v5 (_v3) and v6 (_v4)
//                  can be tried with different parameter values
// vFin (11/2026): for PTTs_stage1_H_vFin; the same scheme and parameter names as parameters_3_E_vFin.vh:
//                 STCs are trimmed with 4 extra fractional bits (x16 scale), sixteenths as (in*k)>>4 (sixteenths_withMul);
//                 MAX_INT_BITS_H -> NUM_DECODED_INT_BITS_H, OUT_MSB_H -> OUT_IGNORE_MSB_H (number of ignored MSBs);
//                 new: NUM_TRIM_BITS_H (was 14, hard-coded in PTTs_stage1_H), TOTAL_SUM_BITS_H is now used (was 14+5, hard-coded)
//
// !!! CHOOSE NUM_TRIM_BITS_H, TOTAL_SUM_BITS_H, IN_IGNORE_MSB_H AND OUT_IGNORE_MSB_H CAREFULLY !!!
// - NUM_DECODED_INT_BITS_H: width of the decoded integer (5e4m -> int). Keep 27: float_5e4m_to_int (vFin) gives all ones
//   for exponents whose decoded value would have more than 27 bits.
// - NUM_TRIM_BITS_H: integer bits per STC that go into summation (plus 4 fractional bits, added in the code).
//   Window of the decoded integer: IN_IGNORE_MSB_H MSBs are ignored, the next NUM_TRIM_BITS_H+4 bits
//   [NUM_DECODED_INT_BITS_H-1-IN_IGNORE_MSB_H -: NUM_TRIM_BITS_H+4] are kept and rounded with the next lower bit;
//   if there are not enough decoded bits below it, zeros are appended (no error).
// - IN_IGNORE_MSB_H: 0 <= IN_IGNORE_MSB_H <= NUM_DECODED_INT_BITS_H-NUM_TRIM_BITS_H; STCs with any ignored MSB = 1 are
//   saturated to NUM_TRIM_BITS_H+4 ones. A wrong value stops elaboration (ERROR_trim_sat_round_IGNORE_MSB_out_of_range).
// - TOTAL_SUM_BITS_H = NUM_TRIM_BITS_H + ceil(log2(largest sum of coefficients of one output, in units of 16/16)).
//   Every term k/16*STC is <= STC (sixteenths_withMul: (STC*k)>>4, never above the exact value), so e.g. a sum of
//   coefficients <= 2 (32/16) needs +1 bit, <= 8 needs +3 bits, <= 16 needs +4 bits.
//   (Worst case, all coefficients 16/16: + ceil(log2(number of STCs that contribute to one output)).)
//   A TOO SMALL TOTAL_SUM_BITS_H IS NOT DETECTED: the sum silently wraps around (no saturation)!
//   It must be checked again for every new mapping (CE_H_*.vh).
// - OUT_IGNORE_MSB_H: the final sum has TOTAL_SUM_BITS_H+4 bits ([TOTAL_SUM_BITS_H+3 : 0], the 4 LSBs are sixteenths);
//   its OUT_IGNORE_MSB_H MSBs are ignored, the next 19 bits [TOTAL_SUM_BITS_H+3-OUT_IGNORE_MSB_H -: 19] are rounded with the
//   next lower bit and encoded in 4e4m; if any ignored MSB is 1, the sum is saturated to 19 ones (= 8'hFF).
//   0 <= OUT_IGNORE_MSB_H <= TOTAL_SUM_BITS_H+4-19 (otherwise elaboration stops).
// - THE OUTPUT SCALE DEPENDS ON THE PARAMETERS: the LSB of the encoded value is 2^(TOTAL_SUM_BITS_H-15-OUT_IGNORE_MSB_H)/16
//   of the LSB of the trimmed STC, and the LSB of the trimmed STC is 2^(NUM_DECODED_INT_BITS_H-IN_IGNORE_MSB_H-NUM_TRIM_BITS_H)
//   of the decoded integer. Whoever reads the 4e4m outputs (PackerTMux, Stage 2) must know the values used.
//   With the values below: input bits [14:1] (integer) + [0] and 3 appended zeros (sixteenths), no rounding bit; final sum
//   22 bits; encoded bits [19:1], rounded with bit 0 (1/16); output LSB = 1/8 of the trimmed STC = 2^-2 of the decoded integer
//   (the same 19 bits of the sum as OUT_MSB_H = 19 in design v8, where the sum had 14+5+4 = 23 bits).
parameter 
NUM_DOUBLESTREAMS_IN_H = 180,
NUM_OUTPUTS_H = 600,
IN_DLY_H = 3,		// number of input registers in unpacker_PTTs_doubleStreamIF_H (>=1); keep equal to IN_DLY_E so H and E stay aligned
// modif 11/2026 (v3): output delay chain in PTTs_stage1_H_v9
OUT_DLY_H = 2,		// number of output delay registers after out_H_mc, towards PackerTMux (>=0, 0 = no chain);
					// keep equal to OUT_DLY_E so H and E stay aligned; every stage adds 1 clk320 cycle of latency
NUM_DECODED_INT_BITS_H = 27,	// width of the decoded integer (5e4m -> int), before trimming (vFin: was MAX_INT_BITS_H)
NUM_TRIM_BITS_H = 15,		// number of integer bits per STC that go into summation (vFin: + 4 fractional bits, added in the code)
TOTAL_SUM_BITS_H = 15+4,	// vFin: +4, the largest sum of coefficients of one output in CE_H_dummy_20x30_241217.vh is 133/16 (8.31) <= 16
// modif 11/2026 (v2): saturation and rounding at the input and at the output
IN_IGNORE_MSB_H = 0,		// number of MSBs of the decoded 27-bit integer that are ignored (0..NUM_DECODED_INT_BITS_H-NUM_TRIM_BITS_H);
							// bits [26-IN_IGNORE_MSB_H -: NUM_TRIM_BITS_H+4] are kept and rounded with the next lower bit,
							// if any ignored MSB is 1, the STC is saturated to NUM_TRIM_BITS_H+4 ones
OUT_IGNORE_MSB_H = 0		// number of ignored MSBs of the final sum (14+4+4 = 22 bits, [21:0]), 0..TOTAL_SUM_BITS_H+4-19 (0..3);
							// bits [21-OUT_IGNORE_MSB_H -: 19] are encoded, rounded with the next lower bit,
							// if any ignored MSB is 1, the sum is saturated to 19 ones (= 8'hFF)
							// (vFin: was OUT_MSB_H = 19 with a 23-bit sum, the same bits [19:1])
// TOTAL_SUM_BITS_H should be NUM_TRIM_BITS_H + *number of additional bits created by summation
// ie. if there are at most 5-8 STCs that are being summed up to form a trigger tower, in that case
// TOTAL_SUM_BITS_H = NUM_TRIM_BITS_H + 3
// if there is a trigger tower created from 9-16 STCs
// TOTAL_SUM_BITS_H = NUM_TRIM_BITS_H + 4
// if there is a trigger tower created from 17-32 STCs
// TOTAL_SUM_BITS_H = NUM_TRIM_BITS_H + 5
// and so on... (this is the worst case with all coefficients 16/16, see TOTAL_SUM_BITS_H above)
