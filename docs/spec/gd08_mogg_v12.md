# gd08 mogg version 12 (RB2): key derivation — COMPLETE, verified
Evidence: static read of the RB2 executable (Ghidra) for steps 1-3 and 5; step 4 effective key from public format notes. Verified on songs/hellothere.mogg (header index 3) and songs/masterexploder.mogg (index 1): both decrypt to "HMXA", 00 02, zeros, then "vorbis" in the first page. No clock is involved.
1. Header bytes after the seek map (72 B, all little-endian): 16 B nonce (the CTR counter, same use as v11), u64 A, u64 B, 16 B "alt mask" (other-platform path), 16 B "mask block", u64 n. Only the low 32 bits of A, B and n are used.
2. Base key: hidden-key table entry (n mod 6) + 6. The table has 12 entries of 32 B each, and each entry is an obfuscated 32-char hex string. To decode an entry: repeat 14 rounds of 6 byte-swap passes over the 32 B (r(x) = (x+19) mod 32; i = 0..7 in every pass):
   P1 swap(r(4i),4i+2),swap(r(4i+3),4i+1); P2 swap(4(7-i)+1,4i+2),swap(4(7-i),4i+3); P3 as P2 but r() on the first index of the first swap; P4 as P2 but r() on the first index of the second swap; P5 as P2 but r() on 4i+2; P6 as P2 but r() on 4i+3.
   Then XOR with 32 B of mask: s=0xEB; 8 times s=(s*0x19660E+0x3C6EF35F) mod 2^32, each s written little-endian. Then hex-decode the 32 chars to 16 B. Check: entry 0 decodes to the v11 key 37B2E2B9...DBE4. Entry 9 is a4222a5c8cb3b9aafd0113736b4fa138.
   Decoded table (entries 6..11 are the ones used, index = n mod 6 + 6; entries 0..5 only feed the alt-mask cross-check):
   k[0] = 37b2e2b91c74fa9e388108ea3623dbe4
   k[1] = 34e9a8ee9e12eeae987f6a84977980db
   k[2] = 60038ecfbd31ceeb5e680f995e8ba58d
   k[3] = 752f58d18318d5d1105c95976424421b
   k[4] = 4a5a4d5deeb47c28112114e1681c37be
   k[5] = f48e1a591ff00dd7250ec99654e01bb2
   k[6] = f4b0741a99833c0e29360c2fa0f1ea13
   k[7] = df600ccc86924f5991ce094094404658
   k[8] = 7843a61c739719f8635605342449e4e2
   k[9] = a4222a5c8cb3b9aafd0113736b4fa138
   k[10] = 1100458a2090d9884fe08e6c24d4a86f
   k[11] = cac08c4c04552e4d2e3bab4ca98f8af9
   Verified: every entry 6..11 decrypts a real song to "HMXA" (n mod 6 = 0..5 are entries 6..11).
3. Grind (A, B): L(s)=(s*0x19660D+0x3C6EF35F) mod 2^32. Table T[0..255]: s=A; T[i]=(s>>3)&31, then s=L(s). Pickers return the next unused value in 0..31: s=L(s), v=(s>>2)&31, repeat until v is unused. The op names come from a picker seeded 0xD5 (the k-th op in the list below gets name pick k). The 32 switch cases come from a picker seeded B (case c gets op name pick c).
   For byte i = 0..15 (key bytes already changed stay changed): f=key[i]; for ix in 0,2,...,14: c=T[key[ix]], a=key[ix+1], f=op_c(a,f). Then key[i]=f.
   The 32 ops in list order (all &0xFF; rr(v,s) = (v*257)>>s; ror = 8-bit rotate right; z(v) = 1 if v==0, else 0): a^f; f+a; rr(f,a&7); rr(f,z(a)); (257*z(f))>>z(a); rr(~f,a&7); a^z(f); z(f)+a; (f+a)^a; (f^a)+a; rr(f,z(a))^a; rr(f,a&7)^a; rr(f,a&7)+a; rr(f,z(a))+a; ror(f,1..7)+a (7 ops); ror(f,1..7)^a (7 ops); (ror(f,5)+a)^a; (ror(f,3)+a)^a; (ror(f,3)^a)+a; (ror(f,5)^a)+a.
4. Final key = grind result XOR keymask. Keymask = plain AES-128 ECB decrypt of the 16 B mask block with key 01220038D201788BDDCDD0F0FE3E247F (bytes in file order). That is what the console key service effectively uses after the game sets 6D85A899...3802ED into its user key slot; the console transforms the set key, so the game's key is never used directly. Cross-check: grind with hidden entry (n mod 6) (no +6) XOR the alt mask block gives the same final key (true on both test moggs). Final keys: hellothere a65a3ad01bd98262e17aab7cc3955800, masterexploder a04800c6170ad11e70ab800f16d0d874.
5. Stream: AES-128 CTR exactly as in v11, in 1 KiB chunks. After decryption a v12 stream starts with "HMXA". The game rewrites that to "OggS" and XORs stream bytes 12..15 with H(A,1) and bytes 20..23 with H(B,2). H(v,m): t = v ^ (m==2 ? 0x36363636 : 0x5C5C5C5C); t=L(t); if m==1 then t=L(t) again. The rewrite happens only when H(A,1) or H(B,2) is non-zero.
Status: all steps verified end to end on 2 moggs with different n. beats.mogg (drum trainer) is v11, not v12.
