#include "Tina/TinaRunTime.h"

#include <iostream>

namespace
{
using namespace tzw;

void require(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}
}

int main()
{
    try
    {
        TinaCompiler compiler;
        TinaRunTime runtime;
        const auto execute = [&](const TinaProgram& program) { return runtime.execute(&program); };
        const auto evaluate = [&](const std::string& source)
        {
            return execute(compiler.compile(source, true));
        };
        require(evaluate("5 / 2") == TinaVal{int64_t{2}}, "integer division");
        require(evaluate("-5 / 2") == TinaVal{int64_t{-2}}, "negative integer division");
        require(evaluate("5 / 2.0") == TinaVal{2.5}, "mixed division");
        require(evaluate("5 / 2 + 0.0") == TinaVal{2.0}, "per-operation promotion");
        require(evaluate("20 * 1.25") == TinaVal{25.0}, "mixed multiplication");
        require(evaluate("16777217") == TinaVal{int64_t{16777217}}, "integer literal precision");
        require(evaluate("-9223372036854775808") == TinaVal{int64_t{-9223372036854775807 - 1}}, "minimum integer");
        require(evaluate("false and (1 / 0 == 0)") == TinaVal{false}, "and short-circuit");
        require(evaluate("true or false and (1 / 0 == 0)") == TinaVal{true}, "or short-circuit and precedence");
        require(evaluate("false or true and 1 == 1.0") == TinaVal{true}, "mixed equality and logical precedence");

        const auto formula = compiler.compile("Dmg = 20\r\nDmg *\r\n (attackPower // multiplier\r\n )", false);
        require(runtime.execute(&formula, {}, {{"attackPower", 1.25}}) == TinaVal{25.0}, "formula input");
        require(runtime.execute(&formula, {}, {{"attackPower", 1.5}}) == TinaVal{30.0}, "repeated formula evaluation");
        require(execute(compiler.compile("a = 4; a += 4\na -= 2\na *= 2\na /= 5")) ==
                    TinaVal{int64_t{2}}, "compound assignments and statement separators");

        const auto declarations = compiler.compile(R"Tina(
value = 10
var bonus = 2
function adjust(delta)
{
    var value = delta
    bonus = bonus + value
    return value + bonus
}
[adjust(3), value, bonus]
)Tina");
        require(runtime.execute(&declarations).toStr() == "[8, 10, 5]",
                "top-level declarations, global writes, and local shadowing");

        for (auto source : {"function assign() { missing = 1 }\nassign()",
                            "var missing\nfunction read() { return missing }\nread()",
                            "if (false) { missing = 1 }\nfunction add() { missing += 1 }\nadd()"})
        {
            try
            {
                execute(compiler.compile(source));
                throw std::runtime_error("using an unset global from a function should fail");
            }
            catch (const TinaError& error)
            {
                require(std::string(error.what()) == "global 'missing' has no value",
                        "diagnostic for an unset global");
            }
        }

        const auto indexedWrite = compiler.compile(R"Tina(
array = [[10, 20], [30]]
original = array
calls = 0
function base()
{
    calls += 1
    return array
}
function index()
{
    calls += 10
    return 1
}
function rhs(amount)
{
    array[0][1] = 99
    array = [[100, 200]]
    return amount
}
base()[0][index()] += rhs(5)
[original[0][1], array[0][1], calls]
)Tina");
        require(runtime.execute(&indexedWrite).toStr() == "[25, 200, 11]",
                "evaluate the array and index once, capture the old value before the RHS");

        const auto references = compiler.compile(R"Tina(
var a = 5, b = &a, copy = b, c = 10
*b = 6
b = &c
*b += 2
[*copy, b == &c, copy != b, c, 2 * *copy, &*copy == &a]
)Tina");
        require(execute(references).toStr() == "[6, true, true, 12, 12, true]",
                "references copy, rebind, compare by target, and use normal unary precedence");

        const auto referenceArgument = compiler.compile(R"Tina(
function update(p)
{
    var extra = 3
    *p = [extra]
}
function caller(n)
{
    var p = &n
    update(p)
    return n
}
caller(7)
)Tina");
        require(execute(referenceArgument).toStr() == "[3]", "reference to a live parameter survives a nested call");

        const auto referenceTarget = compiler.compile(R"Tina(
var array = [10, 20], original = array, calls = 0
function index()
{
    calls += 1
    return 0
}
var p = &array[index()]
function rhs()
{
    array = [30, 40]
    p = &array[1]
    return 3
}
*p += rhs()
[original[0], array[1], *p, calls]
)Tina");
        require(execute(referenceTarget).toStr() == "[13, 40, 40, 1]",
                "element address and compound assignment target each resolve once");

        const auto referenceCode = compiler.compile(R"Tina(
var global = 1
var globalRef = &global
function modify()
{
    var local = [2]
    var localRef = &local
    var elementRef = &local[0]
    *elementRef = 3
    var otherRef = &*elementRef
    return *otherRef
}
modify()
)Tina");
        std::vector<ILLocationKind> addressKinds;
        std::vector<ILCommandType> indirectAccess;
        std::vector<size_t> checkedRegisters;
        std::vector<size_t> accessedRegisters;
        for (const auto& command : referenceCode.m_cmdList)
        {
            if (command.m_type == ILCommandType::ADDRESS_OF)
            {
                addressKinds.push_back(command.m_targetKind);
                if (command.m_targetKind == ILLocationKind::LOCAL)
                    require(command.m_B == 4, "local offsets account for locals declared after the access");
            }
            if (command.m_type == ILCommandType::DEREF || command.m_targetKind == ILLocationKind::INDIRECT)
                indirectAccess.push_back(command.m_type);
            if (command.m_type == ILCommandType::DEREF)
                checkedRegisters.push_back(command.m_A);
            if (command.m_targetKind == ILLocationKind::INDIRECT)
                accessedRegisters.push_back(command.m_B);
        }
        require(addressKinds == std::vector<ILLocationKind>{ILLocationKind::GLOBAL, ILLocationKind::LOCAL,
                                                           ILLocationKind::ELEMENT, ILLocationKind::INDIRECT},
                "all location kinds share the address instruction");
        require(indirectAccess == std::vector<ILCommandType>{ILCommandType::DEREF, ILCommandType::STORE,
                                                            ILCommandType::DEREF, ILCommandType::ADDRESS_OF,
                                                            ILCommandType::DEREF, ILCommandType::LOAD},
                "store, address-of, and load validate their references");
        require(checkedRegisters == accessedRegisters, "indirect access reuses the validated value register");

        for (const auto& test : {
                 std::pair{"&(1 + 2)", "expected a variable, array element or dereference after '&'"},
                 std::pair{"*42", "dereference requires a reference"},
                 std::pair{"&missing", "global 'missing' has no value"},
                 std::pair{"&[1][2]", "array index 2 is out of bounds"},
                 std::pair{"function address() { var n = 5; return &n }\n"
                           "function reuse() { var n = 7; return n }\n"
                           "var p = address(); reuse(); *p", "cannot dereference an expired reference"},
                 std::pair{"function address() { var a = [5]; return &a[0] }\n"
                           "var p = address(); *p = 7", "cannot dereference an expired reference"},
                 std::pair{"var array = 0\n"
                           "function address() { array = [5]; return &array[0] }\n"
                           "function destroy() { array = 0; return 7 }\n"
                           "var p = address(); *p = destroy()", "cannot dereference an expired reference"}})
        {
            try
            {
                execute(compiler.compile(test.first));
                throw std::runtime_error("invalid reference operation should fail");
            }
            catch (const TinaError& error)
            {
                require(std::string(error.what()) == test.second, "reference diagnostic");
            }
        }

        const auto functionCase = compiler.compile(R"Tina(
function sum(count)
{
    if (count <= 0)
        return 0
    else
        return count + sum(count - 1)
}
function main()
{
    var i
    i = 0
    while (true)
    {
        i += 1
        if (i == 2) { continue; }
        if (i >= 3) { break }
    }
    print sum(i)
    return i
}
)Tina");
        std::string output;
        TinaRunTime printing([&](const std::string& line) { output = line; });
        require(printing.execute(&functionCase) == TinaVal{int64_t{3}} && output == "6", "function calls and output sink");

        const auto stackCase = compiler.compile(R"Tina(
function callee(arg)
{
    var local = arg
    print local
    return local
}
function caller(arg)
{
    var saved = arg
    callee(saved)
    print saved
    return saved
}
caller(7)
)Tina");
        TinaExecutionState state;
        std::vector<size_t> observedStackPointers;
        TinaRunTime observing([&](const std::string&) { observedStackPointers.push_back(state.getStackPointer()); });
        require(observing.execute(&stackCase, {}, {}, &state) == TinaVal{int64_t{7}} &&
                    observedStackPointers == std::vector<size_t>{4, 2} && state.getStackPointer() == 0,
                "SP includes both frames' arguments and locals and returns to the caller's base");

        auto stackRegister = compiler.compile("3", true);
        stackRegister.m_cmdList = {
            {ILCommandType::LOAD_CONST, {}, 0, 0},
            {ILCommandType::MOV, {}, TINA_SP_REGISTER, 0},
            {ILCommandType::MOV, {}, 0, TINA_SP_REGISTER},
            {ILCommandType::RESTORE_SP, {}},
            {ILCommandType::RET, {}, 0}
        };
        require(execute(stackRegister) == TinaVal{int64_t{3}}, "SP is addressable as a special MOV register");

        auto stackRelative = compiler.compile("3", true);
        ILCmd storeAtTop{ILCommandType::STORE, {}, 0, 1};
        storeAtTop.m_targetKind = ILLocationKind::LOCAL;
        ILCmd loadBelowTop{ILCommandType::LOAD, {}, 0, 2};
        loadBelowTop.m_targetKind = ILLocationKind::LOCAL;
        stackRelative.m_cmdList = {
            {ILCommandType::ADD_SP, {}, 2},
            {ILCommandType::LOAD_CONST, {}, 0, 0},
            storeAtTop,
            {ILCommandType::ADD_SP, {}, 1},
            loadBelowTop,
            {ILCommandType::RESTORE_SP, {}},
            {ILCommandType::RET, {}, 0}
        };
        require(execute(stackRelative) == TinaVal{int64_t{3}}, "local operands use the current SP");

        try
        {
            execute(compiler.compile("function divide(x) { return x / 0 }\n"
                                     "function outer() { return divide(3) }\nouter()"));
            throw std::runtime_error("division by zero in a nested call should fail");
        }
        catch (const TinaError& error)
        {
            require(error.m_location.m_line == 1 && error.m_callStack.size() == 2 &&
                    error.m_callStack[0].first == "outer" && error.m_callStack[0].second.m_line == 2 &&
                    error.m_callStack[1].first == "<top level>" && error.m_callStack[1].second.m_line == 3,
                    "explicit call frames retain the Tina traceback");
        }

        std::string largeProgram = "x = 0\nif (false) {\n";
        for (int i = 0; i < 300; ++i)
            largeProgram += "x += 1\n";
        largeProgram += "}\nx\n";
        require(execute(compiler.compile(largeProgram)) == TinaVal{int64_t{0}}, "wide instruction addresses");

        try
        {
            evaluate("[1][-1]");
            throw std::runtime_error("out-of-bounds index should fail");
        }
        catch (const TinaError& error)
        {
            require(error.m_location.m_column == 4, "array index error location");
        }
        try
        {
            execute(compiler.compile("a = 1\r\nb = )"));
            throw std::runtime_error("invalid expression should fail");
        }
        catch (const TinaError& error)
        {
            require(error.m_location.m_line == 2 && error.m_location.m_column == 5, "syntax error location");
        }
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
