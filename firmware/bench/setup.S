// The scene's textures stay in flash: with the 256 KB buffer there is no room for them in RAM.
.section .flashdata.setup, "a"
.balign 4
.global setup_data, setup_end
setup_data: .incbin "setup.bin"
setup_end:
