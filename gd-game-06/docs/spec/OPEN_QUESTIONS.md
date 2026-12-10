# Open questions

## Q1. Equality between a String and a WString

`engine/src/script/vm.cpp` (the `=` / `==` / `!=` case, ~line 556) calls two
values unequal when their types differ. So an empty plain String never equals
an empty WString. A new save then opens band choice instead of band name entry
(modes.md section 2, "No band named yet").

The spec (boot.md section on script comparison, formats.md) does not say how a
String compares with a WString. Needed: is a String equal to a WString with the
same characters, and is an empty one equal to an empty other? Is the "no band
named yet" test written against the empty String or the empty WString?

Status: not implemented; waiting for an answer from the spec owner.
