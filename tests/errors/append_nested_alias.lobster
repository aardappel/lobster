// EXPECT-ERROR: requires type

class Base:
    x = 1
class Sub : Base
    y = 2

let a = [Sub {}]
let b = append([a], [[Base {}]])
b[0].push(Base {})
