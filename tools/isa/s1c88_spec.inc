# Original, cited S1C88 ISA fact table.
# Source: Epson S1C88 Core CPU Manual, MF658-05 (2001). Section 4.3.3
# (instruction list, pp. 42-58) supplies the encodings, byte lengths,
# bus-cycle counts and flag effects; Appendix A (operation code maps,
# pp. 195-197) supplies the cell map. Every row is an original expression
# of functional facts; no manual table, text or page image is copied.
#
# The manual's 608 is a type count, not a cell count. The cell count is
# derived by enumerating the first-byte, CE and CF spaces (256 + 256 + 256
# = 768 cells) and classifying each cell. cells_valid and cells_undefined
# are derived from the rows by tools/gen-spec.c; no count is hard-coded.
# The manual's 608 is recorded as its type count. Excluding the two
# expansion-prefix cells, this enumeration yields 608 valid instruction
# cells; that equality is a derived result, not a target. The report prints
# the derived valid and undefined counts.
#
# Two manual cross-reference disagreements are resolved in the note column:
#   AND [BR:ll],#nn is D8 in the map and detailed page but DB in the list;
#   D8 is chosen (map plus detail agree).
#   CALL [hhll] reads the high byte at hhll+1 in the table and detail but
#   hhll-1 in the prose; hhll+1 is chosen (table plus detail agree).
#
# 0xCE and 0xCF are expansion-prefix cells, not undefined cells: they select
# the CE and CF subtables. The rows below the schema are one per cell, sorted
# by prefix and byte.
cell|prefix|byte|mnemonic|operands|bytes|cycles_max|cycles_taken|cycles_not_taken|flags|model|cite|note
0:00|0|00|ADD|A,A|1|2|-|-|N,V,C,Z|2/3|manual 4.3.3 p.67|arithmetic
0:01|0|01|ADD|A,B|1|2|-|-|N,V,C,Z|2/3|manual 4.3.3 p.67|arithmetic
0:02|0|02|ADD|A,#nn|2|2|-|-|N,V,C,Z|2/3|manual 4.3.3 p.67|arithmetic
0:03|0|03|ADD|A,[HL]|1|2|-|-|N,V,C,Z|2/3|manual 4.3.3 p.68|arithmetic
0:04|0|04|ADD|A,[BR:ll]|2|3|-|-|N,V,C,Z|2/3|manual 4.3.3 p.67|arithmetic
0:05|0|05|ADD|A,[hhll]|3|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.68|arithmetic
0:06|0|06|ADD|A,[IX]|1|2|-|-|N,V,C,Z|2/3|manual 4.3.3 p.68|arithmetic
0:07|0|07|ADD|A,[IY]|1|2|-|-|N,V,C,Z|2/3|manual 4.3.3 p.68|arithmetic
0:08|0|08|ADC|A,A|1|2|-|-|N,V,C,Z|2/3|manual 4.3.3 p.60|arithmetic
0:09|0|09|ADC|A,B|1|2|-|-|N,V,C,Z|2/3|manual 4.3.3 p.60|arithmetic
0:0A|0|0A|ADC|A,#nn|2|2|-|-|N,V,C,Z|2/3|manual 4.3.3 p.60|arithmetic
0:0B|0|0B|ADC|A,[HL]|1|2|-|-|N,V,C,Z|2/3|manual 4.3.3 p.61|arithmetic
0:0C|0|0C|ADC|A,[BR:ll]|2|3|-|-|N,V,C,Z|2/3|manual 4.3.3 p.60|arithmetic
0:0D|0|0D|ADC|A,[hhll]|3|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.61|arithmetic
0:0E|0|0E|ADC|A,[IX]|1|2|-|-|N,V,C,Z|2/3|manual 4.3.3 p.62|arithmetic
0:0F|0|0F|ADC|A,[IY]|1|2|-|-|N,V,C,Z|2/3|manual 4.3.3 p.62|arithmetic
0:10|0|10|SUB|A,A|1|2|-|-|N,V,C,Z|2/3|manual 4.3.3 p.180|arithmetic
0:11|0|11|SUB|A,B|1|2|-|-|N,V,C,Z|2/3|manual 4.3.3 p.180|arithmetic
0:12|0|12|SUB|A,#nn|2|2|-|-|N,V,C,Z|2/3|manual 4.3.3 p.180|arithmetic
0:13|0|13|SUB|A,[HL]|1|2|-|-|N,V,C,Z|2/3|manual 4.3.3 p.181|arithmetic
0:14|0|14|SUB|A,[BR:ll]|2|3|-|-|N,V,C,Z|2/3|manual 4.3.3 p.180|arithmetic
0:15|0|15|SUB|A,[hhll]|3|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.181|arithmetic
0:16|0|16|SUB|A,[IX]|1|2|-|-|N,V,C,Z|2/3|manual 4.3.3 p.181|arithmetic
0:17|0|17|SUB|A,[IY]|1|2|-|-|N,V,C,Z|2/3|manual 4.3.3 p.181|arithmetic
0:18|0|18|SBC|A,A|1|2|-|-|N,V,C,Z|2/3|manual 4.3.3 p.167|arithmetic
0:19|0|19|SBC|A,B|1|2|-|-|N,V,C,Z|2/3|manual 4.3.3 p.167|arithmetic
0:1A|0|1A|SBC|A,#nn|2|2|-|-|N,V,C,Z|2/3|manual 4.3.3 p.167|arithmetic
0:1B|0|1B|SBC|A,[HL]|1|2|-|-|N,V,C,Z|2/3|manual 4.3.3 p.168|arithmetic
0:1C|0|1C|SBC|A,[BR:ll]|2|3|-|-|N,V,C,Z|2/3|manual 4.3.3 p.167|arithmetic
0:1D|0|1D|SBC|A,[hhll]|3|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.168|arithmetic
0:1E|0|1E|SBC|A,[IX]|1|2|-|-|N,V,C,Z|2/3|manual 4.3.3 p.168|arithmetic
0:1F|0|1F|SBC|A,[IY]|1|2|-|-|N,V,C,Z|2/3|manual 4.3.3 p.168|arithmetic
0:20|0|20|AND|A,A|1|2|-|-|N,Z|2/3|manual 4.3.3 p.75|logic
0:21|0|21|AND|A,B|1|2|-|-|N,Z|2/3|manual 4.3.3 p.75|logic
0:22|0|22|AND|A,#nn|2|2|-|-|N,Z|2/3|manual 4.3.3 p.75|logic
0:23|0|23|AND|A,[HL]|1|2|-|-|N,Z|2/3|manual 4.3.3 p.76|logic
0:24|0|24|AND|A,[BR:ll]|2|3|-|-|N,Z|2/3|manual 4.3.3 p.75|logic
0:25|0|25|AND|A,[hhll]|3|4|-|-|N,Z|2/3|manual 4.3.3 p.76|logic
0:26|0|26|AND|A,[IX]|1|2|-|-|N,Z|2/3|manual 4.3.3 p.76|logic
0:27|0|27|AND|A,[IY]|1|2|-|-|N,Z|2/3|manual 4.3.3 p.76|logic
0:28|0|28|OR|A,A|1|2|-|-|N,Z|2/3|manual 4.3.3 p.149|logic
0:29|0|29|OR|A,B|1|2|-|-|N,Z|2/3|manual 4.3.3 p.149|logic
0:2A|0|2A|OR|A,#nn|2|2|-|-|N,Z|2/3|manual 4.3.3 p.149|logic
0:2B|0|2B|OR|A,[HL]|1|2|-|-|N,Z|2/3|manual 4.3.3 p.150|logic
0:2C|0|2C|OR|A,[BR:ll]|2|3|-|-|N,Z|2/3|manual 4.3.3 p.150|logic
0:2D|0|2D|OR|A,[hhll]|3|4|-|-|N,Z|2/3|manual 4.3.3 p.150|logic
0:2E|0|2E|OR|A,[IX]|1|2|-|-|N,Z|2/3|manual 4.3.3 p.151|logic
0:2F|0|2F|OR|A,[IY]|1|2|-|-|N,Z|2/3|manual 4.3.3 p.151|logic
0:30|0|30|CP|A,A|1|2|-|-|N,V,C,Z|2/3|manual 4.3.3 p.90|compare
0:31|0|31|CP|A,B|1|2|-|-|N,V,C,Z|2/3|manual 4.3.3 p.90|compare
0:32|0|32|CP|A,#nn|2|2|-|-|N,V,C,Z|2/3|manual 4.3.3 p.90|compare
0:33|0|33|CP|A,[HL]|1|2|-|-|N,V,C,Z|2/3|manual 4.3.3 p.91|compare
0:34|0|34|CP|A,[BR:ll]|2|3|-|-|N,V,C,Z|2/3|manual 4.3.3 p.90|compare
0:35|0|35|CP|A,[hhll]|3|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.91|compare
0:36|0|36|CP|A,[IX]|1|2|-|-|N,V,C,Z|2/3|manual 4.3.3 p.92|compare
0:37|0|37|CP|A,[IY]|1|2|-|-|N,V,C,Z|2/3|manual 4.3.3 p.92|compare
0:38|0|38|XOR|A,A|1|2|-|-|N,Z|2/3|manual 4.3.3 p.189|logic
0:39|0|39|XOR|A,B|1|2|-|-|N,Z|2/3|manual 4.3.3 p.189|logic
0:3A|0|3A|XOR|A,#nn|2|2|-|-|N,Z|2/3|manual 4.3.3 p.189|logic
0:3B|0|3B|XOR|A,[HL]|1|2|-|-|N,Z|2/3|manual 4.3.3 p.190|logic
0:3C|0|3C|XOR|A,[BR:ll]|2|3|-|-|N,Z|2/3|manual 4.3.3 p.189|logic
0:3D|0|3D|XOR|A,[hhll]|3|4|-|-|N,Z|2/3|manual 4.3.3 p.190|logic
0:3E|0|3E|XOR|A,[IX]|1|2|-|-|N,Z|2/3|manual 4.3.3 p.190|logic
0:3F|0|3F|XOR|A,[IY]|1|2|-|-|N,Z|2/3|manual 4.3.3 p.190|logic
0:40|0|40|LD|A,A|1|1|-|-|-|2/3|manual 4.3.3 p.115|transfer
0:41|0|41|LD|A,B|1|1|-|-|-|2/3|manual 4.3.3 p.115|transfer
0:42|0|42|LD|A,L|1|1|-|-|-|2/3|manual 4.3.3 p.115|transfer
0:43|0|43|LD|A,H|1|1|-|-|-|2/3|manual 4.3.3 p.115|transfer
0:44|0|44|LD|A,[BR:ll]|2|3|-|-|-|2/3|manual 4.3.3 p.125|transfer
0:45|0|45|LD|A,[HL]|1|2|-|-|-|2/3|manual 4.3.3 p.127|transfer
0:46|0|46|LD|A,[IX]|1|2|-|-|-|2/3|manual 4.3.3 p.129|transfer
0:47|0|47|LD|A,[IY]|1|2|-|-|-|2/3|manual 4.3.3 p.130|transfer
0:48|0|48|LD|B,A|1|1|-|-|-|2/3|manual 4.3.3 p.115|transfer
0:49|0|49|LD|B,B|1|1|-|-|-|2/3|manual 4.3.3 p.115|transfer
0:4A|0|4A|LD|B,L|1|1|-|-|-|2/3|manual 4.3.3 p.115|transfer
0:4B|0|4B|LD|B,H|1|1|-|-|-|2/3|manual 4.3.3 p.115|transfer
0:4C|0|4C|LD|B,[BR:ll]|2|3|-|-|-|2/3|manual 4.3.3 p.125|transfer
0:4D|0|4D|LD|B,[HL]|1|2|-|-|-|2/3|manual 4.3.3 p.127|transfer
0:4E|0|4E|LD|B,[IX]|1|2|-|-|-|2/3|manual 4.3.3 p.129|transfer
0:4F|0|4F|LD|B,[IY]|1|2|-|-|-|2/3|manual 4.3.3 p.130|transfer
0:50|0|50|LD|L,A|1|1|-|-|-|2/3|manual 4.3.3 p.115|transfer
0:51|0|51|LD|L,B|1|1|-|-|-|2/3|manual 4.3.3 p.115|transfer
0:52|0|52|LD|L,L|1|1|-|-|-|2/3|manual 4.3.3 p.115|transfer
0:53|0|53|LD|L,H|1|1|-|-|-|2/3|manual 4.3.3 p.115|transfer
0:54|0|54|LD|L,[BR:ll]|2|3|-|-|-|2/3|manual 4.3.3 p.125|transfer
0:55|0|55|LD|L,[HL]|1|2|-|-|-|2/3|manual 4.3.3 p.127|transfer
0:56|0|56|LD|L,[IX]|1|2|-|-|-|2/3|manual 4.3.3 p.129|transfer
0:57|0|57|LD|L,[IY]|1|2|-|-|-|2/3|manual 4.3.3 p.130|transfer
0:58|0|58|LD|H,A|1|1|-|-|-|2/3|manual 4.3.3 p.115|transfer
0:59|0|59|LD|H,B|1|1|-|-|-|2/3|manual 4.3.3 p.115|transfer
0:5A|0|5A|LD|H,L|1|1|-|-|-|2/3|manual 4.3.3 p.115|transfer
0:5B|0|5B|LD|H,H|1|1|-|-|-|2/3|manual 4.3.3 p.115|transfer
0:5C|0|5C|LD|H,[BR:ll]|2|3|-|-|-|2/3|manual 4.3.3 p.125|transfer
0:5D|0|5D|LD|H,[HL]|1|2|-|-|-|2/3|manual 4.3.3 p.127|transfer
0:5E|0|5E|LD|H,[IX]|1|2|-|-|-|2/3|manual 4.3.3 p.129|transfer
0:5F|0|5F|LD|H,[IY]|1|2|-|-|-|2/3|manual 4.3.3 p.130|transfer
0:60|0|60|LD|[IX],A|1|2|-|-|-|2/3|manual 4.3.3 p.119|transfer
0:61|0|61|LD|[IX],B|1|2|-|-|-|2/3|manual 4.3.3 p.119|transfer
0:62|0|62|LD|[IX],L|1|2|-|-|-|2/3|manual 4.3.3 p.119|transfer
0:63|0|63|LD|[IX],H|1|2|-|-|-|2/3|manual 4.3.3 p.119|transfer
0:64|0|64|LD|[IX],[BR:ll]|2|4|-|-|-|2/3|manual 4.3.3 p.126|transfer
0:65|0|65|LD|[IX],[HL]|1|3|-|-|-|2/3|manual 4.3.3 p.128|transfer
0:66|0|66|LD|[IX],[IX]|1|3|-|-|-|2/3|manual 4.3.3 p.130|transfer
0:67|0|67|LD|[IX],[IY]|1|3|-|-|-|2/3|manual 4.3.3 p.131|transfer
0:68|0|68|LD|[HL],A|1|2|-|-|-|2/3|manual 4.3.3 p.118|transfer
0:69|0|69|LD|[HL],B|1|2|-|-|-|2/3|manual 4.3.3 p.118|transfer
0:6A|0|6A|LD|[HL],L|1|2|-|-|-|2/3|manual 4.3.3 p.118|transfer
0:6B|0|6B|LD|[HL],H|1|2|-|-|-|2/3|manual 4.3.3 p.118|transfer
0:6C|0|6C|LD|[HL],[BR:ll]|2|4|-|-|-|2/3|manual 4.3.3 p.126|transfer
0:6D|0|6D|LD|[HL],[HL]|1|3|-|-|-|2/3|manual 4.3.3 p.128|transfer
0:6E|0|6E|LD|[HL],[IX]|1|3|-|-|-|2/3|manual 4.3.3 p.129|transfer
0:6F|0|6F|LD|[HL],[IY]|1|3|-|-|-|2/3|manual 4.3.3 p.131|transfer
0:70|0|70|LD|[IY],A|1|2|-|-|-|2/3|manual 4.3.3 p.119|transfer
0:71|0|71|LD|[IY],B|1|2|-|-|-|2/3|manual 4.3.3 p.119|transfer
0:72|0|72|LD|[IY],L|1|2|-|-|-|2/3|manual 4.3.3 p.119|transfer
0:73|0|73|LD|[IY],H|1|2|-|-|-|2/3|manual 4.3.3 p.119|transfer
0:74|0|74|LD|[IY],[BR:ll]|2|4|-|-|-|2/3|manual 4.3.3 p.126|transfer
0:75|0|75|LD|[IY],[HL]|1|3|-|-|-|2/3|manual 4.3.3 p.128|transfer
0:76|0|76|LD|[IY],[IX]|1|3|-|-|-|2/3|manual 4.3.3 p.130|transfer
0:77|0|77|LD|[IY],[IY]|1|3|-|-|-|2/3|manual 4.3.3 p.131|transfer
0:78|0|78|LD|[BR:ll],A|2|3|-|-|-|2/3|manual 4.3.3 p.117|transfer
0:79|0|79|LD|[BR:ll],B|2|3|-|-|-|2/3|manual 4.3.3 p.117|transfer
0:7A|0|7A|LD|[BR:ll],L|2|3|-|-|-|2/3|manual 4.3.3 p.117|transfer
0:7B|0|7B|LD|[BR:ll],H|2|3|-|-|-|2/3|manual 4.3.3 p.117|transfer
0:7C|0|7C|undefined|-|1|0|-|-|-|-|manual App. A p.195|Undefined Code Area
0:7D|0|7D|LD|[BR:ll],[HL]|2|4|-|-|-|2/3|manual 4.3.3 p.128|transfer
0:7E|0|7E|LD|[BR:ll],[IX]|2|4|-|-|-|2/3|manual 4.3.3 p.129|transfer
0:7F|0|7F|LD|[BR:ll],[IY]|2|4|-|-|-|2/3|manual 4.3.3 p.131|transfer
0:80|0|80|INC|A|1|2|-|-|Z|2/3|manual 4.3.3 p.106|increment
0:81|0|81|INC|B|1|2|-|-|Z|2/3|manual 4.3.3 p.106|increment
0:82|0|82|INC|L|1|2|-|-|Z|2/3|manual 4.3.3 p.106|increment
0:83|0|83|INC|H|1|2|-|-|Z|2/3|manual 4.3.3 p.106|increment
0:84|0|84|INC|BR|1|2|-|-|Z|2/3|manual 4.3.3 p.106|increment
0:85|0|85|INC|[BR:ll]|2|4|-|-|Z|2/3|manual 4.3.3 p.107|increment
0:86|0|86|INC|[HL]|1|3|-|-|Z|2/3|manual 4.3.3 p.107|increment
0:87|0|87|INC|SP|1|2|-|-|Z|2/3|manual 4.3.3 p.108|increment
0:88|0|88|DEC|A|1|2|-|-|Z|2/3|manual 4.3.3 p.102|decrement
0:89|0|89|DEC|B|1|2|-|-|Z|2/3|manual 4.3.3 p.102|decrement
0:8A|0|8A|DEC|L|1|2|-|-|Z|2/3|manual 4.3.3 p.102|decrement
0:8B|0|8B|DEC|H|1|2|-|-|Z|2/3|manual 4.3.3 p.102|decrement
0:8C|0|8C|DEC|BR|1|2|-|-|Z|2/3|manual 4.3.3 p.102|decrement
0:8D|0|8D|DEC|[BR:ll]|2|4|-|-|Z|2/3|manual 4.3.3 p.102|decrement
0:8E|0|8E|DEC|[HL]|1|3|-|-|Z|2/3|manual 4.3.3 p.103|decrement
0:8F|0|8F|DEC|SP|1|2|-|-|Z|2/3|manual 4.3.3 p.103|decrement
0:90|0|90|INC|BA|1|2|-|-|Z|2/3|manual 4.3.3 p.107|increment
0:91|0|91|INC|HL|1|2|-|-|Z|2/3|manual 4.3.3 p.107|increment
0:92|0|92|INC|IX|1|2|-|-|Z|2/3|manual 4.3.3 p.107|increment
0:93|0|93|INC|IY|1|2|-|-|Z|2/3|manual 4.3.3 p.107|increment
0:94|0|94|BIT|A,B|1|2|-|-|N,Z|2/3|manual 4.3.3 p.81|bit test
0:95|0|95|BIT|[HL],#nn|2|3|-|-|N,Z|2/3|manual 4.3.3 p.82|bit test
0:96|0|96|BIT|A,#nn|2|2|-|-|N,Z|2/3|manual 4.3.3 p.81|bit test
0:97|0|97|BIT|B,#nn|2|2|-|-|N,Z|2/3|manual 4.3.3 p.81|bit test
0:98|0|98|DEC|BA|1|2|-|-|Z|2/3|manual 4.3.3 p.103|decrement
0:99|0|99|DEC|HL|1|2|-|-|Z|2/3|manual 4.3.3 p.103|decrement
0:9A|0|9A|DEC|IX|1|2|-|-|Z|2/3|manual 4.3.3 p.103|decrement
0:9B|0|9B|DEC|IY|1|2|-|-|Z|2/3|manual 4.3.3 p.103|decrement
0:9C|0|9C|AND|SC,#nn|2|3|-|-|I1,I0,U,D,N,V,C,Z|2/3|manual 4.3.3 p.79|writes the SC flag register
0:9D|0|9D|OR|SC,#nn|2|3|-|-|I1,I0,U,D,N,V,C,Z|2/3|manual 4.3.3 p.153|writes the SC flag register
0:9E|0|9E|XOR|SC,#nn|2|3|-|-|I1,I0,U,D,N,V,C,Z|2/3|manual 4.3.3 p.193|logic
0:9F|0|9F|LD|SC,#nn|2|3|-|-|I1,I0,U,D,N,V,C,Z|2/3|manual 4.3.3 p.122|transfer
0:A0|0|A0|PUSH|BA|1|4|-|-|-|2/3|manual 4.3.3 p.158|stack control
0:A1|0|A1|PUSH|HL|1|4|-|-|-|2/3|manual 4.3.3 p.158|stack control
0:A2|0|A2|PUSH|IX|1|4|-|-|-|2/3|manual 4.3.3 p.158|stack control
0:A3|0|A3|PUSH|IY|1|4|-|-|-|2/3|manual 4.3.3 p.158|stack control
0:A4|0|A4|PUSH|BR|1|3|-|-|-|2/3|manual 4.3.3 p.159|stack control
0:A5|0|A5|PUSH|EP|1|3|-|-|-|2/3 only|manual 4.3.3 p.159|stack control
0:A6|0|A6|PUSH|IP|1|4|-|-|-|2/3|manual 4.3.3 p.159|stack control
0:A7|0|A7|PUSH|SC|1|3|-|-|-|2/3|manual 4.3.3 p.160|stack control
0:A8|0|A8|POP|BA|1|3|-|-|-|2/3|manual 4.3.3 p.155|stack control
0:A9|0|A9|POP|HL|1|3|-|-|-|2/3|manual 4.3.3 p.155|stack control
0:AA|0|AA|POP|IX|1|3|-|-|-|2/3|manual 4.3.3 p.155|stack control
0:AB|0|AB|POP|IY|1|3|-|-|-|2/3|manual 4.3.3 p.155|stack control
0:AC|0|AC|POP|BR|1|2|-|-|-|2/3|manual 4.3.3 p.156|stack control
0:AD|0|AD|POP|EP|1|2|-|-|-|2/3 only|manual 4.3.3 p.156|stack control
0:AE|0|AE|POP|IP|1|3|-|-|-|2/3|manual 4.3.3 p.156|stack control
0:AF|0|AF|POP|SC|1|2|-|-|I1,I0,U,D,N,V,C,Z|2/3|manual 4.3.3 p.156|stack control
0:B0|0|B0|LD|A,#nn|2|2|-|-|-|2/3|manual 4.3.3 p.122|transfer
0:B1|0|B1|LD|B,#nn|2|2|-|-|-|2/3|manual 4.3.3 p.122|transfer
0:B2|0|B2|LD|L,#nn|2|2|-|-|-|2/3|manual 4.3.3 p.122|transfer
0:B3|0|B3|LD|H,#nn|2|2|-|-|-|2/3|manual 4.3.3 p.122|transfer
0:B4|0|B4|LD|BR,#hh|2|2|-|-|-|2/3|manual 4.3.3 p.122|transfer
0:B5|0|B5|LD|[HL],#nn|2|3|-|-|-|2/3|manual 4.3.3 p.124|transfer
0:B6|0|B6|LD|[IX],#nn|2|3|-|-|-|2/3|manual 4.3.3 p.125|transfer
0:B7|0|B7|LD|[IY],#nn|2|3|-|-|-|2/3|manual 4.3.3 p.125|transfer
0:B8|0|B8|LD|BA,[hhll]|3|5|-|-|-|2/3|manual 4.3.3 p.144|transfer
0:B9|0|B9|LD|HL,[hhll]|3|5|-|-|-|2/3|manual 4.3.3|transfer
0:BA|0|BA|LD|IX,[hhll]|3|5|-|-|-|2/3|manual 4.3.3 p.144|transfer
0:BB|0|BB|LD|IY,[hhll]|3|5|-|-|-|2/3|manual 4.3.3 p.144|transfer
0:BC|0|BC|LD|[hhll],BA|3|5|-|-|-|2/3|manual 4.3.3 p.140|transfer
0:BD|0|BD|LD|[hhll],HL|3|5|-|-|-|2/3|manual 4.3.3 p.140|transfer
0:BE|0|BE|LD|[hhll],IX|3|5|-|-|-|2/3|manual 4.3.3 p.140|transfer
0:BF|0|BF|LD|[hhll],IY|3|5|-|-|-|2/3|manual 4.3.3 p.140|transfer
0:C0|0|C0|ADD|BA,#mmnn|3|3|-|-|N,V,C,Z|2/3|manual 4.3.3 p.72|arithmetic
0:C1|0|C1|ADD|HL,#mmnn|3|3|-|-|N,V,C,Z|2/3|manual 4.3.3 p.72|arithmetic
0:C2|0|C2|ADD|IX,#mmnn|3|3|-|-|N,V,C,Z|2/3|manual 4.3.3 p.73|arithmetic
0:C3|0|C3|ADD|IY,#mmnn|3|3|-|-|N,V,C,Z|2/3|manual 4.3.3 p.74|arithmetic
0:C4|0|C4|LD|BA,#mmnn|3|3|-|-|-|2/3|manual 4.3.3 p.143|transfer
0:C5|0|C5|LD|HL,#mmnn|3|3|-|-|-|2/3|manual 4.3.3|transfer
0:C6|0|C6|LD|IX,#mmnn|3|3|-|-|-|2/3|manual 4.3.3 p.143|transfer
0:C7|0|C7|LD|IY,#mmnn|3|3|-|-|-|2/3|manual 4.3.3 p.143|transfer
0:C8|0|C8|EX|BA,HL|1|3|-|-|-|2/3|manual 4.3.3 p.105|exchange
0:C9|0|C9|EX|BA,IX|1|3|-|-|-|2/3|manual 4.3.3 p.105|exchange
0:CA|0|CA|EX|BA,IY|1|3|-|-|-|2/3|manual 4.3.3 p.105|exchange
0:CB|0|CB|EX|BA,SP|1|3|-|-|-|2/3|manual 4.3.3 p.105|exchange
0:CC|0|CC|EX|A,B|1|2|-|-|-|2/3|manual 4.3.3 p.105|exchange
0:CD|0|CD|EX|A,[HL]|1|3|-|-|-|2/3|manual 4.3.3 p.105|exchange
0:CE|0|CE|EXPAND|-|1|0|-|-|-|2/3|manual App. A p.195|first byte expands to the CE subtable (2nd operation code)
0:CF|0|CF|EXPAND|-|1|0|-|-|-|2/3|manual App. A p.195|first byte expands to the CF subtable (2nd operation code)
0:D0|0|D0|SUB|BA,#mmnn|3|3|-|-|N,V,C,Z|2/3|manual 4.3.3 p.185|arithmetic
0:D1|0|D1|SUB|HL,#mmnn|3|3|-|-|N,V,C,Z|2/3|manual 4.3.3 p.185|arithmetic
0:D2|0|D2|SUB|IX,#mmnn|3|3|-|-|N,V,C,Z|2/3|manual 4.3.3 p.186|arithmetic
0:D3|0|D3|SUB|IY,#mmnn|3|3|-|-|N,V,C,Z|2/3|manual 4.3.3 p.187|arithmetic
0:D4|0|D4|CP|BA,#mmnn|3|3|-|-|N,V,C,Z|2/3|manual 4.3.3 p.97|compare
0:D5|0|D5|CP|HL,#mmnn|3|3|-|-|N,V,C,Z|2/3|manual 4.3.3 p.98|compare
0:D6|0|D6|CP|IX,#mmnn|3|3|-|-|N,V,C,Z|2/3|manual 4.3.3 p.99|compare
0:D7|0|D7|CP|IY,#mmnn|3|3|-|-|N,V,C,Z|2/3|manual 4.3.3 p.99|compare
0:D8|0|D8|AND|[BR:ll],#nn|3|5|-|-|N,Z|2/3|manual 4.3.3 p.48; map p.195; detail p.79|manual list prints DB; map p.195 and detail p.79 agree on D8, so D8 is recorded
0:D9|0|D9|OR|[BR:ll],#nn|3|5|-|-|N,Z|2/3|manual 4.3.3 p.153|logic
0:DA|0|DA|XOR|[BR:ll],#nn|3|5|-|-|N,Z|2/3|manual 4.3.3 p.193|logic
0:DB|0|DB|CP|[BR:ll],#nn|3|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.95; map p.195; detail p.95|map p.195 and detail p.95 place CP at DB; the list's AND at DB is the same D8/DB cross-reference error
0:DC|0|DC|BIT|[BR:ll],#nn|3|4|-|-|N,Z|2/3|manual 4.3.3 p.82|bit test
0:DD|0|DD|LD|[BR:ll],#nn|3|4|-|-|-|2/3|manual 4.3.3 p.124|transfer
0:DE|0|DE|PACK|-|1|2|-|-|-|2/3|manual 4.3.3 p.155|pack
0:DF|0|DF|UPCK|-|1|2|-|-|-|2/3|manual 4.3.3 p.188|unpack
0:E0|0|E0|CARS|C,rr|2|5|5|2|-|2/3|manual 4.3.3 p.87|conditional subroutine; taken 5 / not-taken 2
0:E1|0|E1|CARS|NC,rr|2|5|5|2|-|2/3|manual 4.3.3 p.87|conditional subroutine; taken 5 / not-taken 2
0:E2|0|E2|CARS|Z,rr|2|5|5|2|-|2/3|manual 4.3.3 p.87|conditional subroutine; taken 5 / not-taken 2
0:E3|0|E3|CARS|NZ,rr|2|5|5|2|-|2/3|manual 4.3.3 p.87|conditional subroutine; taken 5 / not-taken 2
0:E4|0|E4|JRS|C,rr|2|2|2|2|-|2/3|manual 4.3.3 p.113|conditional relative jump
0:E5|0|E5|JRS|NC,rr|2|2|2|2|-|2/3|manual 4.3.3 p.113|conditional relative jump
0:E6|0|E6|JRS|Z,rr|2|2|2|2|-|2/3|manual 4.3.3 p.113|conditional relative jump
0:E7|0|E7|JRS|NZ,rr|2|2|2|2|-|2/3|manual 4.3.3 p.113|conditional relative jump
0:E8|0|E8|CARL|C,qqrr|3|6|6|3|-|2/3|manual 4.3.3 p.85|conditional long subroutine; taken 6 / not-taken 3
0:E9|0|E9|CARL|NC,qqrr|3|6|6|3|-|2/3|manual 4.3.3 p.85|conditional long subroutine; taken 6 / not-taken 3
0:EA|0|EA|CARL|Z,qqrr|3|6|6|3|-|2/3|manual 4.3.3 p.85|conditional long subroutine; taken 6 / not-taken 3
0:EB|0|EB|CARL|NZ,qqrr|3|6|6|3|-|2/3|manual 4.3.3 p.85|conditional long subroutine; taken 6 / not-taken 3
0:EC|0|EC|JRL|C,qqrr|3|3|3|3|-|2/3|manual 4.3.3 p.111|conditional long relative jump
0:ED|0|ED|JRL|NC,qqrr|3|3|3|3|-|2/3|manual 4.3.3 p.111|conditional long relative jump
0:EE|0|EE|JRL|Z,qqrr|3|3|3|3|-|2/3|manual 4.3.3 p.111|conditional long relative jump
0:EF|0|EF|JRL|NZ,qqrr|3|3|3|3|-|2/3|manual 4.3.3 p.111|conditional long relative jump
0:F0|0|F0|CARS|rr|2|5|-|-|-|2/3|manual 4.3.3 p.86|unconditional subroutine
0:F1|0|F1|JRS|rr|2|2|-|-|-|2/3|manual 4.3.3 p.112|unconditional relative jump
0:F2|0|F2|CARL|qqrr|3|6|-|-|-|2/3|manual 4.3.3 p.84|unconditional long subroutine
0:F3|0|F3|JRL|qqrr|3|3|-|-|-|2/3|manual 4.3.3 p.110|unconditional long relative jump
0:F4|0|F4|JP|HL|1|2|-|-|-|2/3|manual 4.3.3 p.109|jump to HL; CB<-NB in MODEL2/3
0:F5|0|F5|DJR|NZ,rr|2|4|4|4|Z|2/3|manual 4.3.3 p.104|decrement B and jump; Z reflects the decremented B
0:F6|0|F6|SWAP|A|1|2|-|-|-|2/3|manual 4.3.3 p.188|nibble exchange
0:F7|0|F7|SWAP|[HL]|1|3|-|-|-|2/3|manual 4.3.3 p.188|nibble exchange
0:F8|0|F8|RET|-|1|4|-|-|-|2/3|manual 4.3.3 p.161|return; pops PC and CB, NB<-CB
0:F9|0|F9|RETE|-|1|5|-|-|I1,I0,U,D,N,V,C,Z|2/3|manual 4.3.3 p.161|return from exception; pops SC, PC and CB
0:FA|0|FA|RETS|-|1|6|-|-|-|2/3|manual 4.3.3 p.162|return from subroutine; pops PC and CB
0:FB|0|FB|CALL|[hhll]|3|8|-|-|-|2/3|manual 4.3.3 p.57; detail p.83; prose p.16|pushed PC; high byte read at hhll+1 (table/detail; prose hhll-1 is a typo)
0:FC|0|FC|INT|[kk]|2|8|-|-|-|2/3|manual 4.3.3 p.108|software interrupt; pushes CB, PC and SC
0:FD|0|FD|JP|[kk]|2|4|-|-|-|2/3|manual 4.3.3 p.109|indirect jump through the vector table
0:FE|0|FE|undefined|-|1|0|-|-|-|-|manual App. A p.195|Undefined Code Area
0:FF|0|FF|NOP|-|1|2|-|-|-|2/3|manual 4.3.3 p.149|system control
CE:00|CE|00|ADD|A,[IX+dd]|3|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.69|arithmetic
CE:01|CE|01|ADD|A,[IY+dd]|3|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.69|arithmetic
CE:02|CE|02|ADD|A,[IX+L]|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.69|arithmetic
CE:03|CE|03|ADD|A,[IY+L]|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.69|arithmetic
CE:04|CE|04|ADD|[HL],A|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.70|arithmetic
CE:05|CE|05|ADD|[HL],#nn|3|5|-|-|N,V,C,Z|2/3|manual 4.3.3 p.70|arithmetic
CE:06|CE|06|ADD|[HL],[IX]|2|5|-|-|N,V,C,Z|2/3|manual 4.3.3 p.71|arithmetic
CE:07|CE|07|ADD|[HL],[IY]|2|5|-|-|N,V,C,Z|2/3|manual 4.3.3 p.71|arithmetic
CE:08|CE|08|ADC|A,[IX+dd]|3|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.62|arithmetic
CE:09|CE|09|ADC|A,[IY+dd]|3|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.62|arithmetic
CE:0A|CE|0A|ADC|A,[IX+L]|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.63|arithmetic
CE:0B|CE|0B|ADC|A,[IY+L]|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.63|arithmetic
CE:0C|CE|0C|ADC|[HL],A|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.63|arithmetic
CE:0D|CE|0D|ADC|[HL],#nn|3|5|-|-|N,V,C,Z|2/3|manual 4.3.3 p.64|arithmetic
CE:0E|CE|0E|ADC|[HL],[IX]|2|5|-|-|N,V,C,Z|2/3|manual 4.3.3 p.64|arithmetic
CE:0F|CE|0F|ADC|[HL],[IY]|2|5|-|-|N,V,C,Z|2/3|manual 4.3.3 p.64|arithmetic
CE:10|CE|10|SUB|A,[IX+dd]|3|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.182|arithmetic
CE:11|CE|11|SUB|A,[IY+dd]|3|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.182|arithmetic
CE:12|CE|12|SUB|A,[IX+L]|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.182|arithmetic
CE:13|CE|13|SUB|A,[IY+L]|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.182|arithmetic
CE:14|CE|14|SUB|[HL],A|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.183|arithmetic
CE:15|CE|15|SUB|[HL],#nn|3|5|-|-|N,V,C,Z|2/3|manual 4.3.3 p.183|arithmetic
CE:16|CE|16|SUB|[HL],[IX]|2|5|-|-|N,V,C,Z|2/3|manual 4.3.3 p.184|arithmetic
CE:17|CE|17|SUB|[HL],[IY]|2|5|-|-|N,V,C,Z|2/3|manual 4.3.3 p.184|arithmetic
CE:18|CE|18|SBC|A,[IX+dd]|3|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.169|arithmetic
CE:19|CE|19|SBC|A,[IY+dd]|3|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.169|arithmetic
CE:1A|CE|1A|SBC|A,[IX+L]|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.169|arithmetic
CE:1B|CE|1B|SBC|A,[IY+L]|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.169|arithmetic
CE:1C|CE|1C|SBC|[HL],A|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.170|arithmetic
CE:1D|CE|1D|SBC|[HL],#nn|3|5|-|-|N,V,C,Z|2/3|manual 4.3.3 p.170|arithmetic
CE:1E|CE|1E|SBC|[HL],[IX]|2|5|-|-|N,V,C,Z|2/3|manual 4.3.3 p.171|arithmetic
CE:1F|CE|1F|SBC|[HL],[IY]|2|5|-|-|N,V,C,Z|2/3|manual 4.3.3 p.171|arithmetic
CE:20|CE|20|AND|A,[IX+dd]|3|4|-|-|N,Z|2/3|manual 4.3.3 p.77|logic
CE:21|CE|21|AND|A,[IY+dd]|3|4|-|-|N,Z|2/3|manual 4.3.3 p.77|logic
CE:22|CE|22|AND|A,[IX+L]|2|4|-|-|N,Z|2/3|manual 4.3.3 p.77|logic
CE:23|CE|23|AND|A,[IY+L]|2|4|-|-|N,Z|2/3|manual 4.3.3 p.77|logic
CE:24|CE|24|AND|[HL],A|2|4|-|-|N,Z|2/3|manual 4.3.3 p.79|logic
CE:25|CE|25|AND|[HL],#nn|3|5|-|-|N,Z|2/3|manual 4.3.3 p.80|logic
CE:26|CE|26|AND|[HL],[IX]|2|5|-|-|N,Z|2/3|manual 4.3.3 p.80|logic
CE:27|CE|27|AND|[HL],[IY]|2|5|-|-|N,Z|2/3|manual 4.3.3 p.80|logic
CE:28|CE|28|OR|A,[IX+dd]|3|4|-|-|N,Z|2/3|manual 4.3.3 p.151|logic
CE:29|CE|29|OR|A,[IY+dd]|3|4|-|-|N,Z|2/3|manual 4.3.3 p.151|logic
CE:2A|CE|2A|OR|A,[IX+L]|2|4|-|-|N,Z|2/3|manual 4.3.3 p.152|logic
CE:2B|CE|2B|OR|A,[IY+L]|2|4|-|-|N,Z|2/3|manual 4.3.3 p.152|logic
CE:2C|CE|2C|OR|[HL],A|2|4|-|-|N,Z|2/3|manual 4.3.3 p.154|logic
CE:2D|CE|2D|OR|[HL],#nn|3|5|-|-|N,Z|2/3|manual 4.3.3 p.154|logic
CE:2E|CE|2E|OR|[HL],[IX]|2|5|-|-|N,Z|2/3|manual 4.3.3 p.154|logic
CE:2F|CE|2F|OR|[HL],[IY]|2|5|-|-|N,Z|2/3|manual 4.3.3 p.154|logic
CE:30|CE|30|CP|A,[IX+dd]|3|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.92|compare
CE:31|CE|31|CP|A,[IY+dd]|3|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.92|compare
CE:32|CE|32|CP|A,[IX+L]|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.93|compare
CE:33|CE|33|CP|A,[IY+L]|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.93|compare
CE:34|CE|34|CP|[HL],A|2|3|-|-|N,V,C,Z|2/3|manual 4.3.3 p.95|compare
CE:35|CE|35|CP|[HL],#nn|3|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.96|compare
CE:36|CE|36|CP|[HL],[IX]|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.96|compare
CE:37|CE|37|CP|[HL],[IY]|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.96|compare
CE:38|CE|38|XOR|A,[IX+dd]|3|4|-|-|N,Z|2/3|manual 4.3.3 p.191|logic
CE:39|CE|39|XOR|A,[IY+dd]|3|4|-|-|N,Z|2/3|manual 4.3.3 p.191|logic
CE:3A|CE|3A|XOR|A,[IX+L]|2|4|-|-|N,Z|2/3|manual 4.3.3 p.191|logic
CE:3B|CE|3B|XOR|A,[IY+L]|2|4|-|-|N,Z|2/3|manual 4.3.3 p.191|logic
CE:3C|CE|3C|XOR|[HL],A|2|4|-|-|N,Z|2/3|manual 4.3.3 p.193|logic
CE:3D|CE|3D|XOR|[HL],#nn|3|5|-|-|N,Z|2/3|manual 4.3.3 p.194|logic
CE:3E|CE|3E|XOR|[HL],[IX]|2|5|-|-|N,Z|2/3|manual 4.3.3 p.194|logic
CE:3F|CE|3F|XOR|[HL],[IY]|2|5|-|-|N,Z|2/3|manual 4.3.3 p.194|logic
CE:40|CE|40|LD|A,[IX+dd]|3|4|-|-|-|2/3|manual 4.3.3 p.132|transfer
CE:41|CE|41|LD|A,[IY+dd]|3|4|-|-|-|2/3|manual 4.3.3 p.133|transfer
CE:42|CE|42|LD|A,[IX+L]|2|4|-|-|-|2/3|manual 4.3.3 p.135|transfer
CE:43|CE|43|LD|A,[IY+L]|2|4|-|-|-|2/3|manual 4.3.3 p.136|transfer
CE:44|CE|44|LD|[IX+dd],A|3|4|-|-|-|2/3|manual 4.3.3 p.120|transfer
CE:45|CE|45|LD|[IY+dd],A|3|4|-|-|-|2/3|manual 4.3.3 p.120|transfer
CE:46|CE|46|LD|[IX+L],A|2|4|-|-|-|2/3|manual 4.3.3 p.121|transfer
CE:47|CE|47|LD|[IY+L],A|2|4|-|-|-|2/3|manual 4.3.3 p.121|transfer
CE:48|CE|48|LD|B,[IX+dd]|3|4|-|-|-|2/3|manual 4.3.3 p.132|transfer
CE:49|CE|49|LD|B,[IY+dd]|3|4|-|-|-|2/3|manual 4.3.3 p.133|transfer
CE:4A|CE|4A|LD|B,[IX+L]|2|4|-|-|-|2/3|manual 4.3.3 p.135|transfer
CE:4B|CE|4B|LD|B,[IY+L]|2|4|-|-|-|2/3|manual 4.3.3 p.136|transfer
CE:4C|CE|4C|LD|[IX+dd],B|3|4|-|-|-|2/3|manual 4.3.3 p.120|transfer
CE:4D|CE|4D|LD|[IY+dd],B|3|4|-|-|-|2/3|manual 4.3.3 p.120|transfer
CE:4E|CE|4E|LD|[IX+L],B|2|4|-|-|-|2/3|manual 4.3.3 p.121|transfer
CE:4F|CE|4F|LD|[IY+L],B|2|4|-|-|-|2/3|manual 4.3.3 p.121|transfer
CE:50|CE|50|LD|L,[IX+dd]|3|4|-|-|-|2/3|manual 4.3.3 p.132|transfer
CE:51|CE|51|LD|L,[IY+dd]|3|4|-|-|-|2/3|manual 4.3.3 p.133|transfer
CE:52|CE|52|LD|L,[IX+L]|2|4|-|-|-|2/3|manual 4.3.3 p.135|transfer
CE:53|CE|53|LD|L,[IY+L]|2|4|-|-|-|2/3|manual 4.3.3 p.136|transfer
CE:54|CE|54|LD|[IX+dd],L|3|4|-|-|-|2/3|manual 4.3.3 p.120|transfer
CE:55|CE|55|LD|[IY+dd],L|3|4|-|-|-|2/3|manual 4.3.3 p.120|transfer
CE:56|CE|56|LD|[IX+L],L|2|4|-|-|-|2/3|manual 4.3.3 p.121|transfer
CE:57|CE|57|LD|[IY+L],L|2|4|-|-|-|2/3|manual 4.3.3 p.121|transfer
CE:58|CE|58|LD|H,[IX+dd]|3|4|-|-|-|2/3|manual 4.3.3 p.132|transfer
CE:59|CE|59|LD|H,[IY+dd]|3|4|-|-|-|2/3|manual 4.3.3 p.133|transfer
CE:5A|CE|5A|LD|H,[IX+L]|2|4|-|-|-|2/3|manual 4.3.3 p.135|transfer
CE:5B|CE|5B|LD|H,[IY+L]|2|4|-|-|-|2/3|manual 4.3.3 p.136|transfer
CE:5C|CE|5C|LD|[IX+dd],H|3|4|-|-|-|2/3|manual 4.3.3 p.120|transfer
CE:5D|CE|5D|LD|[IY+dd],H|3|4|-|-|-|2/3|manual 4.3.3 p.120|transfer
CE:5E|CE|5E|LD|[IX+L],H|2|4|-|-|-|2/3|manual 4.3.3 p.121|transfer
CE:5F|CE|5F|LD|[IY+L],H|2|4|-|-|-|2/3|manual 4.3.3 p.121|transfer
CE:60|CE|60|LD|[HL],[IX+dd]|3|5|-|-|-|2/3|manual 4.3.3 p.132|transfer
CE:61|CE|61|LD|[HL],[IY+dd]|3|5|-|-|-|2/3|manual 4.3.3 p.134|transfer
CE:62|CE|62|LD|[HL],[IX+L]|2|5|-|-|-|2/3|manual 4.3.3 p.135|transfer
CE:63|CE|63|LD|[HL],[IY+L]|2|5|-|-|-|2/3|manual 4.3.3 p.137|transfer
CE:64|CE|64|undefined|-|1|0|-|-|-|-|manual App. A p.196|Undefined Code Area
CE:65|CE|65|undefined|-|1|0|-|-|-|-|manual App. A p.196|Undefined Code Area
CE:66|CE|66|undefined|-|1|0|-|-|-|-|manual App. A p.196|Undefined Code Area
CE:67|CE|67|undefined|-|1|0|-|-|-|-|manual App. A p.196|Undefined Code Area
CE:68|CE|68|LD|[IX],[IX+dd]|3|5|-|-|-|2/3|manual 4.3.3 p.133|transfer
CE:69|CE|69|LD|[IX],[IY+dd]|3|5|-|-|-|2/3|manual 4.3.3 p.134|transfer
CE:6A|CE|6A|LD|[IX],[IX+L]|2|5|-|-|-|2/3|manual 4.3.3 p.136|transfer
CE:6B|CE|6B|LD|[IX],[IY+L]|2|5|-|-|-|2/3|manual 4.3.3 p.137|transfer
CE:6C|CE|6C|undefined|-|1|0|-|-|-|-|manual App. A p.196|Undefined Code Area
CE:6D|CE|6D|undefined|-|1|0|-|-|-|-|manual App. A p.196|Undefined Code Area
CE:6E|CE|6E|undefined|-|1|0|-|-|-|-|manual App. A p.196|Undefined Code Area
CE:6F|CE|6F|undefined|-|1|0|-|-|-|-|manual App. A p.196|Undefined Code Area
CE:70|CE|70|undefined|-|1|0|-|-|-|-|manual App. A p.196|Undefined Code Area
CE:71|CE|71|undefined|-|1|0|-|-|-|-|manual App. A p.196|Undefined Code Area
CE:72|CE|72|undefined|-|1|0|-|-|-|-|manual App. A p.196|Undefined Code Area
CE:73|CE|73|undefined|-|1|0|-|-|-|-|manual App. A p.196|Undefined Code Area
CE:74|CE|74|undefined|-|1|0|-|-|-|-|manual App. A p.196|Undefined Code Area
CE:75|CE|75|undefined|-|1|0|-|-|-|-|manual App. A p.196|Undefined Code Area
CE:76|CE|76|undefined|-|1|0|-|-|-|-|manual App. A p.196|Undefined Code Area
CE:77|CE|77|undefined|-|1|0|-|-|-|-|manual App. A p.196|Undefined Code Area
CE:78|CE|78|LD|[IY],[IX+dd]|3|5|-|-|-|2/3|manual 4.3.3 p.133|transfer
CE:79|CE|79|LD|[IY],[IY+dd]|3|5|-|-|-|2/3|manual 4.3.3 p.134|transfer
CE:7A|CE|7A|LD|[IY],[IX+L]|2|5|-|-|-|2/3|manual 4.3.3 p.136|transfer
CE:7B|CE|7B|LD|[IY],[IY+L]|2|5|-|-|-|2/3|manual 4.3.3 p.137|transfer
CE:7C|CE|7C|undefined|-|1|0|-|-|-|-|manual App. A p.196|Undefined Code Area
CE:7D|CE|7D|undefined|-|1|0|-|-|-|-|manual App. A p.196|Undefined Code Area
CE:7E|CE|7E|undefined|-|1|0|-|-|-|-|manual App. A p.196|Undefined Code Area
CE:7F|CE|7F|undefined|-|1|0|-|-|-|-|manual App. A p.196|Undefined Code Area
CE:80|CE|80|SLA|A|2|3|-|-|N,V,C,Z|2/3|manual 4.3.3 p.173|shift
CE:81|CE|81|SLA|B|2|3|-|-|N,V,C,Z|2/3|manual 4.3.3 p.173|shift
CE:82|CE|82|SLA|[BR:ll]|3|5|-|-|N,V,C,Z|2/3|manual 4.3.3 p.174|shift
CE:83|CE|83|SLA|[HL]|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.174|shift
CE:84|CE|84|SLL|A|2|3|-|-|N,C,Z|2/3|manual 4.3.3 p.175|shift
CE:85|CE|85|SLL|B|2|3|-|-|N,C,Z|2/3|manual 4.3.3 p.175|shift
CE:86|CE|86|SLL|[BR:ll]|3|5|-|-|N,C,Z|2/3|manual 4.3.3 p.175|shift
CE:87|CE|87|SLL|[HL]|2|4|-|-|N,C,Z|2/3|manual 4.3.3 p.176|shift
CE:88|CE|88|SRA|A|2|3|-|-|N,C,Z|2/3|manual 4.3.3 p.177|shift
CE:89|CE|89|SRA|B|2|3|-|-|N,C,Z|2/3|manual 4.3.3 p.177|shift
CE:8A|CE|8A|SRA|[BR:ll]|3|5|-|-|N,C,Z|2/3|manual 4.3.3 p.177|shift
CE:8B|CE|8B|SRA|[HL]|2|4|-|-|N,C,Z|2/3|manual 4.3.3 p.178|shift
CE:8C|CE|8C|SRL|A|2|3|-|-|C,Z|2/3|manual 4.3.3 p.178|shift
CE:8D|CE|8D|SRL|B|2|3|-|-|C,Z|2/3|manual 4.3.3 p.178|shift
CE:8E|CE|8E|SRL|[BR:ll]|3|5|-|-|C,Z|2/3|manual 4.3.3 p.179|shift
CE:8F|CE|8F|SRL|[HL]|2|4|-|-|C,Z|2/3|manual 4.3.3 p.179|shift
CE:90|CE|90|RL|A|2|3|-|-|N,C,Z|2/3|manual 4.3.3 p.162|rotate
CE:91|CE|91|RL|B|2|3|-|-|N,C,Z|2/3|manual 4.3.3 p.162|rotate
CE:92|CE|92|RL|[BR:ll]|3|5|-|-|N,C,Z|2/3|manual 4.3.3 p.163|rotate
CE:93|CE|93|RL|[HL]|2|4|-|-|N,C,Z|2/3|manual 4.3.3 p.163|rotate
CE:94|CE|94|RLC|A|2|3|-|-|N,C,Z|2/3|manual 4.3.3 p.163|rotate
CE:95|CE|95|RLC|B|2|3|-|-|N,C,Z|2/3|manual 4.3.3 p.163|rotate
CE:96|CE|96|RLC|[BR:ll]|3|5|-|-|N,C,Z|2/3|manual 4.3.3 p.164|rotate
CE:97|CE|97|RLC|[HL]|2|4|-|-|N,C,Z|2/3|manual 4.3.3 p.164|rotate
CE:98|CE|98|RR|A|2|3|-|-|N,C,Z|2/3|manual 4.3.3 p.164|rotate
CE:99|CE|99|RR|B|2|3|-|-|N,C,Z|2/3|manual 4.3.3 p.164|rotate
CE:9A|CE|9A|RR|[BR:ll]|3|5|-|-|N,C,Z|2/3|manual 4.3.3 p.165|rotate
CE:9B|CE|9B|RR|[HL]|2|4|-|-|N,C,Z|2/3|manual 4.3.3 p.165|rotate
CE:9C|CE|9C|RRC|A|2|3|-|-|N,C,Z|2/3|manual 4.3.3 p.166|rotate
CE:9D|CE|9D|RRC|B|2|3|-|-|N,C,Z|2/3|manual 4.3.3 p.166|rotate
CE:9E|CE|9E|RRC|[BR:ll]|3|5|-|-|N,C,Z|2/3|manual 4.3.3 p.166|rotate
CE:9F|CE|9F|RRC|[HL]|2|4|-|-|N,C,Z|2/3|manual 4.3.3 p.166|rotate
CE:A0|CE|A0|CPL|A|2|3|-|-|N,Z|2/3|manual 4.3.3 p.101|auxiliary
CE:A1|CE|A1|CPL|B|2|3|-|-|N,Z|2/3|manual 4.3.3 p.101|auxiliary
CE:A2|CE|A2|CPL|[BR:ll]|3|5|-|-|N,Z|2/3|manual 4.3.3 p.101|auxiliary
CE:A3|CE|A3|CPL|[HL]|2|4|-|-|N,Z|2/3|manual 4.3.3 p.101|auxiliary
CE:A4|CE|A4|NEG|A|2|3|-|-|N,V,C,Z|2/3|manual 4.3.3 p.148|auxiliary
CE:A5|CE|A5|NEG|B|2|3|-|-|N,V,C,Z|2/3|manual 4.3.3 p.148|auxiliary
CE:A6|CE|A6|NEG|[BR:ll]|3|5|-|-|N,V,C,Z|2/3|manual 4.3.3 p.148|auxiliary
CE:A7|CE|A7|NEG|[HL]|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.148|auxiliary
CE:A8|CE|A8|SEP|-|2|3|-|-|-|2/3 only|manual 4.3.3 p.173|sign extension
CE:A9|CE|A9|undefined|-|1|0|-|-|-|-|manual App. A p.196|Unassigned cell in the Appendix A map
CE:AA|CE|AA|undefined|-|1|0|-|-|-|-|manual App. A p.196|Unassigned cell in the Appendix A map
CE:AB|CE|AB|undefined|-|1|0|-|-|-|-|manual App. A p.196|Unassigned cell in the Appendix A map
CE:AC|CE|AC|undefined|-|1|0|-|-|-|-|manual App. A p.196|Unassigned cell in the Appendix A map
CE:AD|CE|AD|undefined|-|1|0|-|-|-|-|manual App. A p.196|Unassigned cell in the Appendix A map
CE:AE|CE|AE|HALT|-|2|3|-|-|-|2/3|manual 4.3.3 p.106|system control
CE:AF|CE|AF|SLP|-|2|3|-|-|-|2/3|manual 4.3.3 p.176|system control
CE:B0|CE|B0|AND|B,#nn|3|3|-|-|N,Z|2/3|manual 4.3.3 p.78|logic
CE:B1|CE|B1|AND|L,#nn|3|3|-|-|N,Z|2/3|manual 4.3.3 p.78|logic
CE:B2|CE|B2|AND|H,#nn|3|3|-|-|N,Z|2/3|manual 4.3.3 p.78|logic
CE:B3|CE|B3|undefined|-|1|0|-|-|-|-|manual App. A p.196|Undefined Code Area
CE:B4|CE|B4|OR|B,#nn|3|3|-|-|N,Z|2/3|manual 4.3.3 p.152|logic
CE:B5|CE|B5|OR|L,#nn|3|3|-|-|N,Z|2/3|manual 4.3.3 p.152|logic
CE:B6|CE|B6|OR|H,#nn|3|3|-|-|N,Z|2/3|manual 4.3.3 p.153|logic
CE:B7|CE|B7|undefined|-|1|0|-|-|-|-|manual App. A p.196|Undefined Code Area
CE:B8|CE|B8|XOR|B,#nn|3|3|-|-|N,Z|2/3|manual 4.3.3 p.192|logic
CE:B9|CE|B9|XOR|L,#nn|3|3|-|-|N,Z|2/3|manual 4.3.3 p.192|logic
CE:BA|CE|BA|XOR|H,#nn|3|3|-|-|N,Z|2/3|manual 4.3.3 p.192|logic
CE:BB|CE|BB|undefined|-|1|0|-|-|-|-|manual App. A p.196|Undefined Code Area
CE:BC|CE|BC|CP|B,#nn|3|3|-|-|N,V,C,Z|2/3|manual 4.3.3 p.93|compare
CE:BD|CE|BD|CP|L,#nn|3|3|-|-|N,V,C,Z|2/3|manual 4.3.3 p.94|compare
CE:BE|CE|BE|CP|H,#nn|3|3|-|-|N,V,C,Z|2/3|manual 4.3.3 p.94|compare
CE:BF|CE|BF|CP|BR,#hh|3|3|-|-|N,V,C,Z|2/3|manual 4.3.3 p.94|compare
CE:C0|CE|C0|LD|A,BR|2|2|-|-|-|2/3|manual 4.3.3 p.115|transfer
CE:C1|CE|C1|LD|A,SC|2|2|-|-|-|2/3|manual 4.3.3 p.115|transfer
CE:C2|CE|C2|LD|BR,A|2|2|-|-|-|2/3|manual 4.3.3 p.116|transfer
CE:C3|CE|C3|LD|SC,A|2|3|-|-|I1,I0,U,D,N,V,C,Z|2/3|manual 4.3.3 p.116|transfer
CE:C4|CE|C4|LD|NB,#bb|3|4|-|-|-|2/3 only|manual 4.3.3 p.123|transfer
CE:C5|CE|C5|LD|EP,#pp|3|3|-|-|-|2/3 only|manual 4.3.3 p.123|transfer
CE:C6|CE|C6|LD|XP,#pp|3|3|-|-|-|2/3 only|manual 4.3.3 p.123|transfer
CE:C7|CE|C7|LD|YP,#pp|3|3|-|-|-|2/3 only|manual 4.3.3 p.124|transfer
CE:C8|CE|C8|LD|A,NB|2|2|-|-|-|2/3 only|manual 4.3.3 p.116|transfer
CE:C9|CE|C9|LD|A,EP|2|2|-|-|-|2/3 only|manual 4.3.3 p.116|transfer
CE:CA|CE|CA|LD|A,XP|2|2|-|-|-|2/3 only|manual 4.3.3 p.116|transfer
CE:CB|CE|CB|LD|A,YP|2|2|-|-|-|2/3 only|manual 4.3.3 p.116|transfer
CE:CC|CE|CC|LD|NB,A|2|3|-|-|-|2/3 only|manual 4.3.3 p.117|transfer
CE:CD|CE|CD|LD|EP,A|2|2|-|-|-|2/3 only|manual 4.3.3 p.117|transfer
CE:CE|CE|CE|LD|XP,A|2|2|-|-|-|2/3 only|manual 4.3.3 p.117|transfer
CE:CF|CE|CF|LD|YP,A|2|2|-|-|-|2/3 only|manual 4.3.3 p.117|transfer
CE:D0|CE|D0|LD|A,[hhll]|4|5|-|-|-|2/3|manual 4.3.3 p.127|transfer
CE:D1|CE|D1|LD|B,[hhll]|4|5|-|-|-|2/3|manual 4.3.3 p.127|transfer
CE:D2|CE|D2|LD|L,[hhll]|4|5|-|-|-|2/3|manual 4.3.3 p.127|transfer
CE:D3|CE|D3|LD|H,[hhll]|4|5|-|-|-|2/3|manual 4.3.3 p.127|transfer
CE:D4|CE|D4|LD|[hhll],A|4|5|-|-|-|2/3|manual 4.3.3 p.118|transfer
CE:D5|CE|D5|LD|[hhll],B|4|5|-|-|-|2/3|manual 4.3.3 p.118|transfer
CE:D6|CE|D6|LD|[hhll],L|4|5|-|-|-|2/3|manual 4.3.3 p.118|transfer
CE:D7|CE|D7|LD|[hhll],H|4|5|-|-|-|2/3|manual 4.3.3 p.118|transfer
CE:D8|CE|D8|MLT|L,A|2|12|-|-|N,Z|1/3|manual 4.3.3 p.147|MODEL1/3 only; HL <- L*A, V=0 and C=0
CE:D9|CE|D9|DIV|-|2|13|-|-|N,V,Z|1/3|manual 4.3.3 p.104|MODEL1/3 only; L <- HL/A, H <- remainder, C=0
CE:DA|CE|DA|undefined|-|1|0|-|-|-|-|manual App. A p.196|Unassigned cell in the Appendix A map
CE:DB|CE|DB|undefined|-|1|0|-|-|-|-|manual App. A p.196|Unassigned cell in the Appendix A map
CE:DC|CE|DC|undefined|-|1|0|-|-|-|-|manual App. A p.196|Unassigned cell in the Appendix A map
CE:DD|CE|DD|undefined|-|1|0|-|-|-|-|manual App. A p.196|Unassigned cell in the Appendix A map
CE:DE|CE|DE|undefined|-|1|0|-|-|-|-|manual App. A p.196|Unassigned cell in the Appendix A map
CE:DF|CE|DF|undefined|-|1|0|-|-|-|-|manual App. A p.196|Unassigned cell in the Appendix A map
CE:E0|CE|E0|JRS|LT,rr|3|3|3|3|-|2/3|manual 4.3.3 p.113|conditional relative jump, [N xor V]=1
CE:E1|CE|E1|JRS|LE,rr|3|3|3|3|-|2/3|manual 4.3.3 p.113|conditional relative jump, Z or [N xor V]=1
CE:E2|CE|E2|JRS|GT,rr|3|3|3|3|-|2/3|manual 4.3.3 p.113|conditional relative jump, Z or [N xor V]=0
CE:E3|CE|E3|JRS|GE,rr|3|3|3|3|-|2/3|manual 4.3.3 p.113|conditional relative jump, [N xor V]=0
CE:E4|CE|E4|JRS|V,rr|3|3|3|3|-|2/3|manual 4.3.3 p.113|conditional relative jump, V=1
CE:E5|CE|E5|JRS|NV,rr|3|3|3|3|-|2/3|manual 4.3.3 p.113|conditional relative jump, V=0
CE:E6|CE|E6|JRS|P,rr|3|3|3|3|-|2/3|manual 4.3.3 p.113|conditional relative jump, N=0
CE:E7|CE|E7|JRS|M,rr|3|3|3|3|-|2/3|manual 4.3.3 p.113|conditional relative jump, N=1
CE:E8|CE|E8|JRS|F0,rr|3|3|3|3|-|2/3|manual 4.3.3 p.113|conditional relative jump, F0=1
CE:E9|CE|E9|JRS|F1,rr|3|3|3|3|-|2/3|manual 4.3.3 p.113|conditional relative jump, F1=1
CE:EA|CE|EA|JRS|F2,rr|3|3|3|3|-|2/3|manual 4.3.3 p.113|conditional relative jump, F2=1
CE:EB|CE|EB|JRS|F3,rr|3|3|3|3|-|2/3|manual 4.3.3 p.113|conditional relative jump, F3=1
CE:EC|CE|EC|JRS|NF0,rr|3|3|3|3|-|2/3|manual 4.3.3 p.113|conditional relative jump, F0=0
CE:ED|CE|ED|JRS|NF1,rr|3|3|3|3|-|2/3|manual 4.3.3 p.113|conditional relative jump, F1=0
CE:EE|CE|EE|JRS|NF2,rr|3|3|3|3|-|2/3|manual 4.3.3 p.113|conditional relative jump, F2=0
CE:EF|CE|EF|JRS|NF3,rr|3|3|3|3|-|2/3|manual 4.3.3 p.113|conditional relative jump, F3=0
CE:F0|CE|F0|CARS|LT,rr|3|6|6|3|-|2/3|manual 4.3.3 p.88|conditional subroutine, [N xor V]=1; taken 6 / not-taken 3
CE:F1|CE|F1|CARS|LE,rr|3|6|6|3|-|2/3|manual 4.3.3 p.88|conditional subroutine, Z or [N xor V]=1; taken 6 / not-taken 3
CE:F2|CE|F2|CARS|GT,rr|3|6|6|3|-|2/3|manual 4.3.3 p.88|conditional subroutine, Z or [N xor V]=0; taken 6 / not-taken 3
CE:F3|CE|F3|CARS|GE,rr|3|6|6|3|-|2/3|manual 4.3.3 p.88|conditional subroutine, [N xor V]=0; taken 6 / not-taken 3
CE:F4|CE|F4|CARS|V,rr|3|6|6|3|-|2/3|manual 4.3.3 p.88|conditional subroutine, V=1; taken 6 / not-taken 3
CE:F5|CE|F5|CARS|NV,rr|3|6|6|3|-|2/3|manual 4.3.3 p.88|conditional subroutine, V=0; taken 6 / not-taken 3
CE:F6|CE|F6|CARS|P,rr|3|6|6|3|-|2/3|manual 4.3.3 p.88|conditional subroutine, N=0; taken 6 / not-taken 3
CE:F7|CE|F7|CARS|M,rr|3|6|6|3|-|2/3|manual 4.3.3 p.88|conditional subroutine, N=1; taken 6 / not-taken 3
CE:F8|CE|F8|CARS|F0,rr|3|6|6|3|-|2/3|manual 4.3.3 p.88|conditional subroutine, F0=1; taken 6 / not-taken 3
CE:F9|CE|F9|CARS|F1,rr|3|6|6|3|-|2/3|manual 4.3.3 p.88|conditional subroutine, F1=1; taken 6 / not-taken 3
CE:FA|CE|FA|CARS|F2,rr|3|6|6|3|-|2/3|manual 4.3.3 p.88|conditional subroutine, F2=1; taken 6 / not-taken 3
CE:FB|CE|FB|CARS|F3,rr|3|6|6|3|-|2/3|manual 4.3.3 p.88|conditional subroutine, F3=1; taken 6 / not-taken 3
CE:FC|CE|FC|CARS|NF0,rr|3|6|6|3|-|2/3|manual 4.3.3 p.88|conditional subroutine, F0=0; taken 6 / not-taken 3
CE:FD|CE|FD|CARS|NF1,rr|3|6|6|3|-|2/3|manual 4.3.3 p.88|conditional subroutine, F1=0; taken 6 / not-taken 3
CE:FE|CE|FE|CARS|NF2,rr|3|6|6|3|-|2/3|manual 4.3.3 p.88|conditional subroutine, F2=0; taken 6 / not-taken 3
CE:FF|CE|FF|CARS|NF3,rr|3|6|6|3|-|2/3|manual 4.3.3 p.88|conditional subroutine, F3=0; taken 6 / not-taken 3
CF:00|CF|00|ADD|BA,BA|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.71|arithmetic
CF:01|CF|01|ADD|BA,HL|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.71|arithmetic
CF:02|CF|02|ADD|BA,IX|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.71|arithmetic
CF:03|CF|03|ADD|BA,IY|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.71|arithmetic
CF:04|CF|04|ADC|BA,BA|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.65|arithmetic
CF:05|CF|05|ADC|BA,HL|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.65|arithmetic
CF:06|CF|06|ADC|BA,IX|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.65|arithmetic
CF:07|CF|07|ADC|BA,IY|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.65|arithmetic
CF:08|CF|08|SUB|BA,BA|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.184|arithmetic
CF:09|CF|09|SUB|BA,HL|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.184|arithmetic
CF:0A|CF|0A|SUB|BA,IX|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.184|arithmetic
CF:0B|CF|0B|SUB|BA,IY|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.184|arithmetic
CF:0C|CF|0C|SBC|BA,BA|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.171|arithmetic
CF:0D|CF|0D|SBC|BA,HL|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.171|arithmetic
CF:0E|CF|0E|SBC|BA,IX|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.171|arithmetic
CF:0F|CF|0F|SBC|BA,IY|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.171|arithmetic
CF:10|CF|10|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:11|CF|11|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:12|CF|12|undefined|-|1|0|-|-|-|-|manual App. A p.197|Undefined Code Area
CF:13|CF|13|undefined|-|1|0|-|-|-|-|manual App. A p.197|Undefined Code Area
CF:14|CF|14|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:15|CF|15|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:16|CF|16|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:17|CF|17|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:18|CF|18|CP|BA,BA|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.97|compare
CF:19|CF|19|CP|BA,HL|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.97|compare
CF:1A|CF|1A|CP|BA,IX|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.97|compare
CF:1B|CF|1B|CP|BA,IY|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.97|compare
CF:1C|CF|1C|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:1D|CF|1D|undefined|-|1|0|-|-|-|-|manual App. A p.197|Undefined Code Area
CF:1E|CF|1E|undefined|-|1|0|-|-|-|-|manual App. A p.197|Undefined Code Area
CF:1F|CF|1F|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:20|CF|20|ADD|HL,BA|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.72|arithmetic
CF:21|CF|21|ADD|HL,HL|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.72|arithmetic
CF:22|CF|22|ADD|HL,IX|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.72|arithmetic
CF:23|CF|23|ADD|HL,IY|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.72|arithmetic
CF:24|CF|24|ADC|HL,BA|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.66|arithmetic
CF:25|CF|25|ADC|HL,HL|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.66|arithmetic
CF:26|CF|26|ADC|HL,IX|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.66|arithmetic
CF:27|CF|27|ADC|HL,IY|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.66|arithmetic
CF:28|CF|28|SUB|HL,BA|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.185|arithmetic
CF:29|CF|29|SUB|HL,HL|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.185|arithmetic
CF:2A|CF|2A|SUB|HL,IX|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.185|arithmetic
CF:2B|CF|2B|SUB|HL,IY|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.185|arithmetic
CF:2C|CF|2C|SBC|HL,BA|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.172|arithmetic
CF:2D|CF|2D|SBC|HL,HL|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.172|arithmetic
CF:2E|CF|2E|SBC|HL,IX|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.172|arithmetic
CF:2F|CF|2F|SBC|HL,IY|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.172|arithmetic
CF:30|CF|30|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:31|CF|31|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:32|CF|32|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:33|CF|33|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:34|CF|34|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:35|CF|35|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:36|CF|36|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:37|CF|37|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:38|CF|38|CP|HL,BA|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.98|compare
CF:39|CF|39|CP|HL,HL|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.98|compare
CF:3A|CF|3A|CP|HL,IX|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.98|compare
CF:3B|CF|3B|CP|HL,IY|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.98|compare
CF:3C|CF|3C|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:3D|CF|3D|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:3E|CF|3E|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:3F|CF|3F|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:40|CF|40|ADD|IX,BA|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.73|arithmetic
CF:41|CF|41|ADD|IX,HL|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.73|arithmetic
CF:42|CF|42|ADD|IY,BA|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.73|arithmetic
CF:43|CF|43|ADD|IY,HL|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.73|arithmetic
CF:44|CF|44|ADD|SP,BA|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.74|arithmetic
CF:45|CF|45|ADD|SP,HL|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.74|arithmetic
CF:46|CF|46|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:47|CF|47|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:48|CF|48|SUB|IX,BA|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.186|arithmetic
CF:49|CF|49|SUB|IX,HL|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.186|arithmetic
CF:4A|CF|4A|SUB|IY,BA|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.186|arithmetic
CF:4B|CF|4B|SUB|IY,HL|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.186|arithmetic
CF:4C|CF|4C|SUB|SP,BA|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.187|arithmetic
CF:4D|CF|4D|SUB|SP,HL|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.187|arithmetic
CF:4E|CF|4E|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:4F|CF|4F|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:50|CF|50|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:51|CF|51|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:52|CF|52|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:53|CF|53|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:54|CF|54|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:55|CF|55|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:56|CF|56|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:57|CF|57|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:58|CF|58|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:59|CF|59|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:5A|CF|5A|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:5B|CF|5B|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:5C|CF|5C|CP|SP,BA|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.100|compare
CF:5D|CF|5D|CP|SP,HL|2|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.100|compare
CF:5E|CF|5E|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:5F|CF|5F|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:60|CF|60|ADC|BA,#mmnn|4|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.65|arithmetic
CF:61|CF|61|ADC|HL,#mmnn|4|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.66|arithmetic
CF:62|CF|62|SBC|BA,#mmnn|4|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.172|arithmetic
CF:63|CF|63|SBC|HL,#mmnn|4|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.172|arithmetic
CF:64|CF|64|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:65|CF|65|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:66|CF|66|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:67|CF|67|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:68|CF|68|ADD|SP,#mmnn|4|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.74|arithmetic
CF:69|CF|69|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:6A|CF|6A|SUB|SP,#mmnn|4|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.187|arithmetic
CF:6B|CF|6B|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:6C|CF|6C|CP|SP,#mmnn|4|4|-|-|N,V,C,Z|2/3|manual 4.3.3 p.100|compare
CF:6D|CF|6D|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:6E|CF|6E|LD|SP,#mmnn|4|4|-|-|-|2/3|manual 4.3.3 p.144|transfer
CF:6F|CF|6F|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:70|CF|70|LD|BA,[SP+dd]|3|6|-|-|-|2/3|manual 4.3.3 p.147|transfer
CF:71|CF|71|LD|HL,[SP+dd]|3|6|-|-|-|2/3|manual 4.3.3|transfer
CF:72|CF|72|LD|IX,[SP+dd]|3|6|-|-|-|2/3|manual 4.3.3 p.147|transfer
CF:73|CF|73|LD|IY,[SP+dd]|3|6|-|-|-|2/3|manual 4.3.3 p.147|transfer
CF:74|CF|74|LD|[SP+dd],BA|3|6|-|-|-|2/3|manual 4.3.3 p.143|transfer
CF:75|CF|75|LD|[SP+dd],HL|3|6|-|-|-|2/3|manual 4.3.3 p.143|transfer
CF:76|CF|76|LD|[SP+dd],IX|3|6|-|-|-|2/3|manual 4.3.3 p.143|transfer
CF:77|CF|77|LD|[SP+dd],IY|3|6|-|-|-|2/3|manual 4.3.3 p.143|transfer
CF:78|CF|78|LD|SP,[hhll]|4|6|-|-|-|2/3|manual 4.3.3 p.145|transfer
CF:79|CF|79|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:7A|CF|7A|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:7B|CF|7B|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:7C|CF|7C|LD|[hhll],SP|4|6|-|-|-|2/3|manual 4.3.3 p.141|transfer
CF:7D|CF|7D|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:7E|CF|7E|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:7F|CF|7F|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:80|CF|80|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:81|CF|81|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:82|CF|82|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:83|CF|83|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:84|CF|84|undefined|-|1|0|-|-|-|-|manual App. A p.197|Undefined Code Area
CF:85|CF|85|undefined|-|1|0|-|-|-|-|manual App. A p.197|Undefined Code Area
CF:86|CF|86|undefined|-|1|0|-|-|-|-|manual App. A p.197|Undefined Code Area
CF:87|CF|87|undefined|-|1|0|-|-|-|-|manual App. A p.197|Undefined Code Area
CF:88|CF|88|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:89|CF|89|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:8A|CF|8A|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:8B|CF|8B|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:8C|CF|8C|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:8D|CF|8D|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:8E|CF|8E|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:8F|CF|8F|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:90|CF|90|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:91|CF|91|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:92|CF|92|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:93|CF|93|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:94|CF|94|undefined|-|1|0|-|-|-|-|manual App. A p.197|Undefined Code Area
CF:95|CF|95|undefined|-|1|0|-|-|-|-|manual App. A p.197|Undefined Code Area
CF:96|CF|96|undefined|-|1|0|-|-|-|-|manual App. A p.197|Undefined Code Area
CF:97|CF|97|undefined|-|1|0|-|-|-|-|manual App. A p.197|Undefined Code Area
CF:98|CF|98|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:99|CF|99|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:9A|CF|9A|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:9B|CF|9B|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:9C|CF|9C|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:9D|CF|9D|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:9E|CF|9E|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:9F|CF|9F|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:A0|CF|A0|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:A1|CF|A1|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:A2|CF|A2|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:A3|CF|A3|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:A4|CF|A4|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:A5|CF|A5|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:A6|CF|A6|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:A7|CF|A7|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:A8|CF|A8|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:A9|CF|A9|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:AA|CF|AA|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:AB|CF|AB|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:AC|CF|AC|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:AD|CF|AD|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:AE|CF|AE|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:AF|CF|AF|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:B0|CF|B0|PUSH|A|2|3|-|-|-|2/3|manual 4.3.3 p.158|stack control
CF:B1|CF|B1|PUSH|B|2|3|-|-|-|2/3|manual 4.3.3 p.158|stack control
CF:B2|CF|B2|PUSH|L|2|3|-|-|-|2/3|manual 4.3.3 p.158|stack control
CF:B3|CF|B3|PUSH|H|2|3|-|-|-|2/3|manual 4.3.3 p.158|stack control
CF:B4|CF|B4|POP|A|2|3|-|-|-|2/3|manual 4.3.3 p.155|stack control
CF:B5|CF|B5|POP|B|2|3|-|-|-|2/3|manual 4.3.3 p.155|stack control
CF:B6|CF|B6|POP|L|2|3|-|-|-|2/3|manual 4.3.3 p.155|stack control
CF:B7|CF|B7|POP|H|2|3|-|-|-|2/3|manual 4.3.3 p.155|stack control
CF:B8|CF|B8|PUSH|ALL|2|12|-|-|-|2/3|manual 4.3.3 p.160|stack control
CF:B9|CF|B9|PUSH|ALE|2|15|-|-|-|2/3|manual 4.3.3 p.160|stack control
CF:BA|CF|BA|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:BB|CF|BB|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:BC|CF|BC|POP|ALL|2|11|-|-|-|2/3|manual 4.3.3 p.157|stack control
CF:BD|CF|BD|POP|ALE|2|14|-|-|-|2/3|manual 4.3.3 p.157|stack control
CF:BE|CF|BE|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:BF|CF|BF|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:C0|CF|C0|LD|BA,[HL]|2|5|-|-|-|2/3|manual 4.3.3 p.145|transfer
CF:C1|CF|C1|LD|HL,[HL]|2|5|-|-|-|2/3|manual 4.3.3|transfer
CF:C2|CF|C2|LD|IX,[HL]|2|5|-|-|-|2/3|manual 4.3.3 p.145|transfer
CF:C3|CF|C3|LD|IY,[HL]|2|5|-|-|-|2/3|manual 4.3.3 p.145|transfer
CF:C4|CF|C4|LD|[HL],BA|2|5|-|-|-|2/3|manual 4.3.3 p.141|transfer
CF:C5|CF|C5|LD|[HL],HL|2|5|-|-|-|2/3|manual 4.3.3 p.141|transfer
CF:C6|CF|C6|LD|[HL],IX|2|5|-|-|-|2/3|manual 4.3.3 p.141|transfer
CF:C7|CF|C7|LD|[HL],IY|2|5|-|-|-|2/3|manual 4.3.3 p.141|transfer
CF:C8|CF|C8|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:C9|CF|C9|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:CA|CF|CA|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:CB|CF|CB|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:CC|CF|CC|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:CD|CF|CD|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:CE|CF|CE|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:CF|CF|CF|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:D0|CF|D0|LD|BA,[IX]|2|5|-|-|-|2/3|manual 4.3.3 p.146|transfer
CF:D1|CF|D1|LD|HL,[IX]|2|5|-|-|-|2/3|manual 4.3.3|transfer
CF:D2|CF|D2|LD|IX,[IX]|2|5|-|-|-|2/3|manual 4.3.3 p.146|transfer
CF:D3|CF|D3|LD|IY,[IX]|2|5|-|-|-|2/3|manual 4.3.3 p.146|transfer
CF:D4|CF|D4|LD|[IX],BA|2|5|-|-|-|2/3|manual 4.3.3 p.142|transfer
CF:D5|CF|D5|LD|[IX],HL|2|5|-|-|-|2/3|manual 4.3.3 p.142|transfer
CF:D6|CF|D6|LD|[IX],IX|2|5|-|-|-|2/3|manual 4.3.3 p.142|transfer
CF:D7|CF|D7|LD|[IX],IY|2|5|-|-|-|2/3|manual 4.3.3 p.142|transfer
CF:D8|CF|D8|LD|BA,[IY]|2|5|-|-|-|2/3|manual 4.3.3 p.146|transfer
CF:D9|CF|D9|LD|HL,[IY]|2|5|-|-|-|2/3|manual 4.3.3|transfer
CF:DA|CF|DA|LD|IX,[IY]|2|5|-|-|-|2/3|manual 4.3.3 p.146|transfer
CF:DB|CF|DB|LD|IY,[IY]|2|5|-|-|-|2/3|manual 4.3.3 p.146|transfer
CF:DC|CF|DC|LD|[IY],BA|2|5|-|-|-|2/3|manual 4.3.3 p.142|transfer
CF:DD|CF|DD|LD|[IY],HL|2|5|-|-|-|2/3|manual 4.3.3 p.142|transfer
CF:DE|CF|DE|LD|[IY],IX|2|5|-|-|-|2/3|manual 4.3.3 p.142|transfer
CF:DF|CF|DF|LD|[IY],IY|2|5|-|-|-|2/3|manual 4.3.3 p.142|transfer
CF:E0|CF|E0|LD|BA,BA|2|2|-|-|-|2/3|manual 4.3.3 p.138|transfer
CF:E1|CF|E1|LD|BA,HL|2|2|-|-|-|2/3|manual 4.3.3 p.138|transfer
CF:E2|CF|E2|LD|BA,IX|2|2|-|-|-|2/3|manual 4.3.3 p.138|transfer
CF:E3|CF|E3|LD|BA,IY|2|2|-|-|-|2/3|manual 4.3.3 p.138|transfer
CF:E4|CF|E4|LD|HL,BA|2|2|-|-|-|2/3|manual 4.3.3 p.138|transfer
CF:E5|CF|E5|LD|HL,HL|2|2|-|-|-|2/3|manual 4.3.3 p.138|transfer
CF:E6|CF|E6|LD|HL,IX|2|2|-|-|-|2/3|manual 4.3.3 p.138|transfer
CF:E7|CF|E7|LD|HL,IY|2|2|-|-|-|2/3|manual 4.3.3 p.138|transfer
CF:E8|CF|E8|LD|IX,BA|2|2|-|-|-|2/3|manual 4.3.3|transfer
CF:E9|CF|E9|LD|IX,HL|2|2|-|-|-|2/3|manual 4.3.3|transfer
CF:EA|CF|EA|LD|IX,IX|2|2|-|-|-|2/3|manual 4.3.3 p.138|transfer
CF:EB|CF|EB|LD|IX,IY|2|2|-|-|-|2/3|manual 4.3.3 p.138|transfer
CF:EC|CF|EC|LD|IY,BA|2|2|-|-|-|2/3|manual 4.3.3 p.138|transfer
CF:ED|CF|ED|LD|IY,HL|2|2|-|-|-|2/3|manual 4.3.3 p.138|transfer
CF:EE|CF|EE|LD|IY,IX|2|2|-|-|-|2/3|manual 4.3.3 p.138|transfer
CF:EF|CF|EF|LD|IY,IY|2|2|-|-|-|2/3|manual 4.3.3 p.138|transfer
CF:F0|CF|F0|LD|SP,BA|2|2|-|-|-|2/3|manual 4.3.3 p.140|transfer
CF:F1|CF|F1|LD|SP,HL|2|2|-|-|-|2/3|manual 4.3.3 p.140|transfer
CF:F2|CF|F2|LD|SP,IX|2|2|-|-|-|2/3|manual 4.3.3 p.140|transfer
CF:F3|CF|F3|LD|SP,IY|2|2|-|-|-|2/3|manual 4.3.3 p.140|transfer
CF:F4|CF|F4|LD|HL,SP|2|2|-|-|-|2/3|manual 4.3.3 p.139|transfer
CF:F5|CF|F5|LD|HL,PC|2|2|-|-|-|2/3|manual 4.3.3 p.139|transfer
CF:F6|CF|F6|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:F7|CF|F7|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:F8|CF|F8|LD|BA,SP|2|2|-|-|-|2/3|manual 4.3.3 p.138|transfer
CF:F9|CF|F9|LD|BA,PC|2|2|-|-|-|2/3|manual 4.3.3 p.138|transfer
CF:FA|CF|FA|LD|IX,SP|2|2|-|-|-|2/3|manual 4.3.3 p.139|transfer
CF:FB|CF|FB|undefined|-|1|0|-|-|-|-|manual App. A p.197|Undefined Code Area
CF:FC|CF|FC|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:FD|CF|FD|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
CF:FE|CF|FE|LD|IY,SP|2|2|-|-|-|2/3|manual 4.3.3 p.139|transfer
CF:FF|CF|FF|undefined|-|1|0|-|-|-|-|manual App. A p.197|Unassigned cell in the Appendix A map
