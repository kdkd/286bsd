function twice(value)
 return value + value
end

report = @()
report[1] = "Lua 1.0 on 286BSD"
print(report[1])
print(twice(1.25))
print("sum = " .. twice(143))
