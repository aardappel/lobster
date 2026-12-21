// EXPECT-OK

var visits = 0
var guard_count = 0
for(5) i:
    while (if i == 1 and guard_count++ == 0: continue else: false):
        pass()
    while (if i == 3: break else: false):
        pass()
    visits++
assert visits == 2
assert guard_count == 1
