%ifdef CONFIG
{
  "RegData": {
    "RAX": "0xC0DE",
    "RDX": "0x1"
  },
  "Mode": "32BIT"
}
%endif

; As irq.asm, the loop closed by a LOOP to a block that is there because a
; jump forward goes to it: no other branch goes back. FEX tests for an
; interrupt only where a loop can close, which must count this one.
; EDX = 1: the flag ended the loop, not the countdown.
mov esp, 0xC0001000
mov dword [0xC0000800], 0
out 0xF0, al
mov ecx, 0x7FFFFFFF
jmp .spin
int3
.spin:
cmp dword [0xC0000800], 0
jne .done
loop .spin
.done:
mov eax, [0xC0000800]
xor edx, edx
test ecx, ecx
setnz dl
xor ecx, ecx ; the countdown and its flags depend on timing (--diff compares runs)
hlt
