cell|prefix|byte|mnemonic|operands|bytes|cycles_max|cycles_taken|cycles_not_taken|flags|model|cite|note
0:00|0|00|ADD|A,A|1|2|-|-|Z,C,V,N|2/3|manual 4.3.3 pp.47-50|
0:01|0|01|ADD|A,B|1|2|-|-|Z,C,V,N|2/3|manual 4.3.3 pp.47-50|
0:02|0|02|ADD|A,#nn|2|2|-|-|Z,C,V,N|2/3|manual 4.3.3 pp.47-50|
0:08|0|08|ADC|A,A|1|2|-|-|Z,C,V,N|2/3|manual 4.3.3 pp.47-50|
0:09|0|09|ADC|A,B|1|2|-|-|Z,C,V,N|2/3|manual 4.3.3 pp.47-50|
0:0A|0|0A|ADC|A,#nn|2|2|-|-|Z,C,V,N|2/3|manual 4.3.3 pp.47-50|
0:10|0|10|SUB|A,A|1|2|-|-|Z,C,V,N|2/3|manual 4.3.3 pp.47-50|
0:11|0|11|SUB|A,B|1|2|-|-|Z,C,V,N|2/3|manual 4.3.3 pp.47-50|
0:12|0|12|SUB|A,#nn|2|2|-|-|Z,C,V,N|2/3|manual 4.3.3 pp.47-50|
0:18|0|18|SBC|A,A|1|2|-|-|Z,C,V,N|2/3|manual 4.3.3 pp.47-50|
0:19|0|19|SBC|A,B|1|2|-|-|Z,C,V,N|2/3|manual 4.3.3 pp.47-50|
0:1A|0|1A|SBC|A,#nn|2|2|-|-|Z,C,V,N|2/3|manual 4.3.3 pp.47-50|
0:20|0|20|AND|A,A|1|2|-|-|Z,N|2/3|manual 4.3.3 pp.47-50|
0:21|0|21|AND|A,B|1|2|-|-|Z,N|2/3|manual 4.3.3 pp.47-50|
0:22|0|22|AND|A,#nn|2|2|-|-|Z,N|2/3|manual 4.3.3 pp.47-50|
0:28|0|28|OR|A,A|1|2|-|-|Z,N|2/3|manual 4.3.3 pp.47-50|
0:29|0|29|OR|A,B|1|2|-|-|Z,N|2/3|manual 4.3.3 pp.47-50|
0:2A|0|2A|OR|A,#nn|2|2|-|-|Z,N|2/3|manual 4.3.3 pp.47-50|
0:30|0|30|CP|A,A|1|2|-|-|Z,C,V,N|2/3|manual 4.3.3 pp.47-50|
0:31|0|31|CP|A,B|1|2|-|-|Z,C,V,N|2/3|manual 4.3.3 pp.47-50|
0:32|0|32|CP|A,#nn|2|2|-|-|Z,C,V,N|2/3|manual 4.3.3 pp.47-50|
0:38|0|38|XOR|A,A|1|2|-|-|Z,N|2/3|manual 4.3.3 pp.47-50|
0:39|0|39|XOR|A,B|1|2|-|-|Z,N|2/3|manual 4.3.3 pp.47-50|
0:3A|0|3A|XOR|A,#nn|2|2|-|-|Z,N|2/3|manual 4.3.3 pp.47-50|
0:40|0|40|LD|A,A|1|1|-|-|-|2/3|manual 4.3.3 p.42|
0:41|0|41|LD|A,B|1|1|-|-|-|2/3|manual 4.3.3 p.42|
0:42|0|42|LD|A,L|1|1|-|-|-|2/3|manual 4.3.3 p.42|
0:43|0|43|LD|A,H|1|1|-|-|-|2/3|manual 4.3.3 p.42|
0:44|0|44|LD|A,[BR:ll]|2|3|-|-|-|2/3|manual 4.3.3 p.43|
0:45|0|45|LD|A,[HL]|1|2|-|-|-|2/3|manual 4.3.3 p.43|
0:46|0|46|LD|A,[IX]|1|2|-|-|-|2/3|manual 4.3.3 p.43|
0:47|0|47|LD|A,[IY]|1|2|-|-|-|2/3|manual 4.3.3 p.43|
0:48|0|48|LD|B,A|1|1|-|-|-|2/3|manual 4.3.3 p.42|
0:49|0|49|LD|B,B|1|1|-|-|-|2/3|manual 4.3.3 p.42|
0:4A|0|4A|LD|B,L|1|1|-|-|-|2/3|manual 4.3.3 p.42|
0:4B|0|4B|LD|B,H|1|1|-|-|-|2/3|manual 4.3.3 p.42|
0:50|0|50|LD|L,A|1|1|-|-|-|2/3|manual 4.3.3 p.42|
0:51|0|51|LD|L,B|1|1|-|-|-|2/3|manual 4.3.3 p.42|
0:52|0|52|LD|L,L|1|1|-|-|-|2/3|manual 4.3.3 p.42|
0:53|0|53|LD|L,H|1|1|-|-|-|2/3|manual 4.3.3 p.42|
0:58|0|58|LD|H,A|1|1|-|-|-|2/3|manual 4.3.3 p.42|
0:59|0|59|LD|H,B|1|1|-|-|-|2/3|manual 4.3.3 p.42|
0:5A|0|5A|LD|H,L|1|1|-|-|-|2/3|manual 4.3.3 p.42|
0:5B|0|5B|LD|H,H|1|1|-|-|-|2/3|manual 4.3.3 p.42|
0:60|0|60|LD|[IX],A|1|2|-|-|-|2/3|manual 4.3.3 p.43|
0:68|0|68|LD|[HL],A|1|2|-|-|-|2/3|manual 4.3.3 p.43|
0:70|0|70|LD|[IY],A|1|2|-|-|-|2/3|manual 4.3.3 p.43|
0:78|0|78|LD|[BR:ll],A|2|3|-|-|-|2/3|manual 4.3.3 p.43|
0:80|0|80|INC|A|1|2|-|-|Z|2/3|manual 4.3.3 p.50|
0:81|0|81|INC|B|1|2|-|-|Z|2/3|manual 4.3.3 p.50|
0:82|0|82|INC|L|1|2|-|-|Z|2/3|manual 4.3.3 p.50|
0:83|0|83|INC|H|1|2|-|-|Z|2/3|manual 4.3.3 p.50|
0:88|0|88|DEC|A|1|2|-|-|Z|2/3|manual 4.3.3 p.50|
0:89|0|89|DEC|B|1|2|-|-|Z|2/3|manual 4.3.3 p.50|
0:8A|0|8A|DEC|L|1|2|-|-|Z|2/3|manual 4.3.3 p.50|
0:8B|0|8B|DEC|H|1|2|-|-|Z|2/3|manual 4.3.3 p.50|
0:A0|0|A0|PUSH|BA|1|4|-|-|-|2/3|manual 4.3.3 p.54|
0:A1|0|A1|PUSH|HL|1|4|-|-|-|2/3|manual 4.3.3 p.54|
0:A2|0|A2|PUSH|IX|1|4|-|-|-|2/3|manual 4.3.3 p.54|
0:A3|0|A3|PUSH|IY|1|4|-|-|-|2/3|manual 4.3.3 p.54|
0:A8|0|A8|POP|BA|1|3|-|-|-|2/3|manual 4.3.3 p.54|
0:A9|0|A9|POP|HL|1|3|-|-|-|2/3|manual 4.3.3 p.54|
0:AA|0|AA|POP|IX|1|3|-|-|-|2/3|manual 4.3.3 p.54|
0:AB|0|AB|POP|IY|1|3|-|-|-|2/3|manual 4.3.3 p.54|
0:B0|0|B0|LD|A,#nn|2|2|-|-|-|2/3|manual 4.3.3 pp.42-43|
0:B1|0|B1|LD|B,#nn|2|2|-|-|-|2/3|manual 4.3.3 pp.42-43|
0:B2|0|B2|LD|L,#nn|2|2|-|-|-|2/3|manual 4.3.3 pp.42-43|
0:B3|0|B3|LD|H,#nn|2|2|-|-|-|2/3|manual 4.3.3 pp.42-43|
0:B4|0|B4|LD|BR,#nn|2|2|-|-|-|2/3|manual 4.3.3 pp.43-44|
0:C4|0|C4|LD|BA,#mmnn|3|3|-|-|-|2/3|manual 4.3.3 pp.45-46|
0:C5|0|C5|LD|HL,#mmnn|3|3|-|-|-|2/3|manual 4.3.3 pp.45-46|
0:C6|0|C6|LD|IX,#mmnn|3|3|-|-|-|2/3|manual 4.3.3 pp.45-46|
0:C7|0|C7|LD|IY,#mmnn|3|3|-|-|-|2/3|manual 4.3.3 pp.45-46|
0:D0|0|D0|undefined|-|1|-|-|-|-|-|manual App. A p.195|Undefined Code Area in the D0-DF block for this seed; plan 05-02 verifies cell-by-cell
0:D1|0|D1|undefined|-|1|-|-|-|-|-|manual App. A p.195|Undefined Code Area in the D0-DF block for this seed; plan 05-02 verifies cell-by-cell
0:D2|0|D2|undefined|-|1|-|-|-|-|-|manual App. A p.195|Undefined Code Area in the D0-DF block for this seed; plan 05-02 verifies cell-by-cell
0:D3|0|D3|undefined|-|1|-|-|-|-|-|manual App. A p.195|Undefined Code Area in the D0-DF block for this seed; plan 05-02 verifies cell-by-cell
0:D4|0|D4|undefined|-|1|-|-|-|-|-|manual App. A p.195|Undefined Code Area in the D0-DF block for this seed; plan 05-02 verifies cell-by-cell
0:D5|0|D5|undefined|-|1|-|-|-|-|-|manual App. A p.195|Undefined Code Area in the D0-DF block for this seed; plan 05-02 verifies cell-by-cell
0:D6|0|D6|undefined|-|1|-|-|-|-|-|manual App. A p.195|Undefined Code Area in the D0-DF block for this seed; plan 05-02 verifies cell-by-cell
0:D7|0|D7|undefined|-|1|-|-|-|-|-|manual App. A p.195|Undefined Code Area in the D0-DF block for this seed; plan 05-02 verifies cell-by-cell
0:D8|0|D8|AND|[BR:ll],#nn|3|5|-|-|Z,N|2/3|manual 4.3.3 p.48; map p.195; detail p.79|Manual list prints DB; map and detail agree on D8, so D8 is recorded
0:D9|0|D9|OR|[BR:ll],#nn|3|5|-|-|Z,N|2/3|manual 4.3.3 p.48; map p.195|
0:DA|0|DA|XOR|[BR:ll],#nn|3|5|-|-|Z,N|2/3|manual 4.3.3 p.49; map p.195|
0:DB|0|DB|undefined|-|1|-|-|-|-|-|manual App. A p.195|Manual list prints DB for AND but map and detail place AND at D8; DB is not assigned in this seed
0:DC|0|DC|undefined|-|1|-|-|-|-|-|manual App. A p.195|Undefined Code Area in the D0-DF block for this seed; plan 05-02 verifies cell-by-cell
0:DD|0|DD|LD|[BR:ll],#nn|3|4|-|-|-|2/3|manual 4.3.3 p.44; map p.195|
0:DE|0|DE|undefined|-|1|-|-|-|-|-|manual App. A p.195|Undefined Code Area in the D0-DF block for this seed; plan 05-02 verifies cell-by-cell
0:DF|0|DF|undefined|-|1|-|-|-|-|-|manual App. A p.195|Undefined Code Area in the D0-DF block for this seed; plan 05-02 verifies cell-by-cell
0:E4|0|E4|JRS|C,rr|2|2|2|2|-|2/3|manual 4.3.3 pp.55-56|
0:E5|0|E5|JRS|NC,rr|2|2|2|2|-|2/3|manual 4.3.3 pp.55-56|
0:E6|0|E6|JRS|Z,rr|2|2|2|2|-|2/3|manual 4.3.3 pp.55-56|
0:E7|0|E7|JRS|NZ,rr|2|2|2|2|-|2/3|manual 4.3.3 pp.55-56|
0:EC|0|EC|JRL|C,qqrr|3|3|3|3|-|2/3|manual 4.3.3 pp.55-56|
0:ED|0|ED|JRL|NC,qqrr|3|3|3|3|-|2/3|manual 4.3.3 pp.55-56|
0:EE|0|EE|JRL|Z,qqrr|3|3|3|3|-|2/3|manual 4.3.3 pp.55-56|
0:EF|0|EF|JRL|NZ,qqrr|3|3|3|3|-|2/3|manual 4.3.3 pp.55-56|
0:F0|0|F0|CARS|rr|2|5|-|-|-|2/3|manual 4.3.3 p.56|
0:F1|0|F1|JRS|rr|2|2|-|-|-|2/3|manual 4.3.3 p.55|
0:F3|0|F3|JRL|qqrr|3|3|-|-|-|2/3|manual 4.3.3 p.55|
0:F8|0|F8|RET|-|1|4|-|-|-|2/3|manual 4.3.3 p.57|
0:FF|0|FF|NOP|-|1|2|-|-|-|2/3|manual 4.3.3 p.57|
CE:40|CE|40|LD|A,[IX+dd]|3|4|-|-|-|2/3|manual 4.3.3 p.43|
CE:41|CE|41|LD|A,[IY+dd]|3|4|-|-|-|2/3|manual 4.3.3 p.43|
CE:44|CE|44|LD|[IX+dd],A|3|4|-|-|-|2/3|manual 4.3.3 p.43|
CE:45|CE|45|LD|[IY+dd],A|3|4|-|-|-|2/3|manual 4.3.3 p.43|
CE:C4|CE|C4|LD|NB,#nn|3|4|-|-|-|2/3|manual 4.3.3 pp.43-44|
CE:C5|CE|C5|LD|EP,#nn|3|3|-|-|-|2/3|manual 4.3.3 pp.43-44|
CE:C6|CE|C6|LD|XP,#nn|3|3|-|-|-|2/3|manual 4.3.3 pp.43-44|
CE:C7|CE|C7|LD|YP,#nn|3|3|-|-|-|2/3|manual 4.3.3 pp.43-44|
CF:6E|CF|6E|LD|SP,#mmnn|4|4|-|-|-|2/3|manual 4.3.3 p.46|
