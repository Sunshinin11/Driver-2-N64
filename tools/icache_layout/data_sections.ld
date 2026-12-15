.data : {
  *(.data.d2_dc_anchor)
}
.sbss : {
  /* variaveis da fila do RSP da libdragon lidas a cada poligono: no comeco do .sbss (indice ~0x0740 do cache de dados), longe da
     pilha dos lacos de desenho (~0x17c0), com quem se expulsavam a cada poligono no lugar padrao */
  *(.sbss.rspq_cur_pointer)
  *(.sbss.rspq_cur_sentinel)
  *(.sbss.rspq_block)
  *(.sbss.__rdpq_syncpoint_at_syncfull)
  *(.sbss.rspq_ctx)
}
.bss : {
  *(.bss.d2_dc_anchor)
  *(.bss.d2_hot)
  *(.bss.d2_hotend)
}
