<div dir="rtl">

# گرامر زبان B-Minor و مستندات پارسر

تحلیلگر نحوی پروژه رو توی فایل `src/parser.cpp` به روش بازگشتی نزولی (Recursive-Descent) و از نوع `LL(2)` پیاده‌سازی کردیم. یعنی به ازای هر غیرپایانه توی گرامر، یه تابع مجزا داخل کلاس `Parser` نوشتیم که هم ساختار کد رو چک می‌کنه و هم هم‌زمان گره‌های درخت نحو انتزاعی (`AST`) رو می‌سازه.

## ۱. گرامر کامل زبان (EBNF)

توی قواعد پایین، `{ X }` یعنی صفر یا چند بار تکرار، `[ X ]` یعنی بخش اختیاری، `( A | B )` یعنی انتخاب بین گزینه‌ها، `'x'` توکن ثابته و اسم‌های با حروف بزرگ (`IDENT`, `INT_LIT`, `STRING_LIT`, `CHAR_LIT`, `BOOL_LIT`) همون توکن‌هایی هستن که از لکسر میان. کامنت‌ها (`//` و `/* */`) رو هم قبل از شروع پارس از جریان توکن‌ها کنار می‌ذاریم تا وسط قواعد دست‌وپاگیر نشن.

<div dir="ltr">

```ebnf
program        ::= { declaration } EOF

(* ---------- Declarations ---------- *)
declaration    ::= IDENT ':' ( function_rest | var_rest )
function_rest  ::= 'function' type '(' [ param_list ] ')' ( ';' | '=' block )
param_list     ::= param { ',' param }
param          ::= IDENT ':' type
var_rest       ::= type [ '=' initializer ] ';'
initializer    ::= expr | '{' [ initializer { ',' initializer } ] '}'

(* ---------- Types ---------- *)
type           ::= 'integer' | 'boolean' | 'char' | 'string' | 'void'
                 | 'array' '[' [ expr ] ']' type

(* ---------- Statements ---------- *)
block          ::= '{' { statement } '}'
statement      ::= declaration
                 | block | if_stmt | while_stmt | for_stmt
                 | return_stmt | print_stmt | expr_stmt
if_stmt        ::= 'if' '(' expr ')' statement [ 'else' statement ]
while_stmt     ::= 'while' '(' expr ')' statement
for_stmt       ::= 'for' '(' [ expr ] ';' [ expr ] ';' [ expr ] ')' statement
return_stmt    ::= 'return' [ expr ] ';'
print_stmt     ::= 'print' [ expr { ',' expr } ] ';'
expr_stmt      ::= expr ';'

(* ---------- Expressions (Lowest -> Highest Precedence) ---------- *)
expr           ::= assignment
assignment     ::= or_expr [ '=' assignment ]
or_expr        ::= and_expr { '||' and_expr }
and_expr       ::= comparison { '&&' comparison }
comparison     ::= additive { ( '<' | '<=' | '>' | '>=' | '==' | '!=' ) additive }
additive       ::= multiplicative { ( '+' | '-' ) multiplicative }
multiplicative ::= exponent { ( '*' | '/' | '%' ) exponent }
exponent       ::= unary [ '^' exponent ]
unary          ::= ( '-' | '!' ) unary | postfix
postfix        ::= primary { '[' expr ']' | '(' [ arg_list ] ')' | '++' | '--' }
arg_list       ::= expr { ',' expr }
primary        ::= INT_LIT | CHAR_LIT | STRING_LIT | BOOL_LIT | IDENT | '(' expr ')'
```

</div>

## ۲. اولویت و شرکت‌پذیری عملگرها

برای اینکه اولویت عملگرها درست دربیاد، قواعد عبارت‌ها رو از پایین‌ترین اولویت (`assignment`) تا بالاترین اولویت (`primary`) به‌صورت لایه‌ای چیدیم. جدول زیر ترتیب اولویت و شرکت‌پذیری هر دسته رو نشون می‌ده:

| اولویت | دسته عملگر | عملگرها | شرکت‌پذیری | قانون متناظر در گرامر |
| :---: | :--- | :--- | :--- | :--- |
| **۱ (کمترین)** | انتساب | `=` | راست‌به‌چپ | `assignment` |
| **۲** | یای منطقی | `\|\|` | چپ‌به‌راست | `or_expr` |
| **۳** | و منطقی | `&&` | چپ‌به‌راست | `and_expr` |
| **۴** | مقایسه‌ای | `<` , `<=` , `>` , `>=` , `==` , `!=` | چپ‌به‌راست | `comparison` |
| **۵** | جمع و تفریق | `+` , `-` | چپ‌به‌راست | `additive` |
| **۶** | ضرب، تقسیم، باقیمانده | `*` , `/` , `%` | چپ‌به‌راست | `multiplicative` |
| **۷** | توان | `^` | راست‌به‌چپ | `exponent` |
| **۸** | عملگرهای یکانی | `-` (منفی) , `!` (نقیض) | راست‌به‌چپ | `unary` |
| **۹ (بیشترین)** | پسوندی و پرانتز | `a[i]` , `f(...)` , `++` , `--` , `(...)` | چپ‌به‌راست | `postfix` / `primary` |

## ۳. سازگاری گرامر با LL(2) و رفع ابهام‌ها

### حذف بازگشت چپ
اگه قواعد عبارت‌ها رو به شکل طبیعی بنویسیم، دچار بازگشت چپ می‌شن (مثلاً `additive ::= additive '+' multiplicative`) که پارسر بازگشتی نزولی توش گیر می‌کنه و کرش می‌کنه. برای حل این مشکل، همه‌ی عملگرهای چپ‌شرکت‌پذیر رو با تکرار EBNF (`{ ... }`) نوشتیم و توی کد با حلقه (`parseLeftAssoc`) پیاده‌سازیشون کردیم. فقط عملگرهای `=` و `^` راست‌شرکت‌پذیر هستن که بازگشت راست دارن و برای پارسر LL کاملاً بی‌خطرن. بازگشت چپ غیرمستقیم هم نداریم، چون توی زنجیره‌ی فراخوانی `expr → ... → postfix → primary` هیچ راهی وجود نداره که بدون مصرف کردن حداقل یک توکن (مثل `'('`) دوباره به `expr` برگردیم.

### مجموعه‌های FIRST و FOLLOW

| غیرپایانه | مجموعه `FIRST` | مجموعه `FOLLOW` |
| :--- | :--- | :--- |
| `type` | `integer`, `boolean`, `char`, `string`, `void`, `array` | `=`, `;`, `,`, `)`, `(` |
| `expr` | `INT_LIT`, `CHAR_LIT`, `STRING_LIT`, `BOOL_LIT`, `IDENT`, `(`, `-`, `!` | `)`, `]`, `,`, `;`, `}` |
| `initializer` | `FIRST(expr)` ∪ `{` | `,`, `}`, `;` |
| `statement` | `IDENT`, `{`, `if`, `while`, `for`, `return`, `print` ∪ `FIRST(expr)` | `}`, `else` ∪ `FIRST(statement)` |
| `declaration` | `IDENT` | `FIRST(statement)` ∪ `}`, `EOF` |

### نقاط تصمیم و نحوه حل تعارض‌ها

| محل تصمیم در گرامر | ابهام ظاهری | چطور حلش کردیم |
| :--- | :--- | :--- |
| `declaration` یا `expr_stmt` | هر دو با `IDENT` شروع می‌شن | **پیش‌نگری LL(2):** پارسر یکی جلوتر رو نگاه می‌کنه (`peek(1)`)؛ اگه `:` دید قطعاً اعلانه (چون توی هیچ عبارتی بعد از شناسه `:` نمیاد)، وگرنه دستور عبارتیه. |
| `function_rest` یا `var_rest` | بعد از `IDENT ':'` میان | مجموعه `FIRST`شون جداست؛ کلمه `function` عضو `FIRST(type)` نیست. |
| `'-'` یکانی یا دودویی | هر دو با توکن `-` میان | از روی موقعیت جدا می‌شن: اولِ عملوند توی `parseUnary` مصرف می‌شه و بعد از عملوند توی `parseAdditive`. |
| **Dangling Else** | توکن `else` هم اولِ بخش اختیاری `if` هست و هم توی `FOLLOW(statement)` | توی `parseIfStmt` حریصانه (Greedy) match می‌کنیم؛ یعنی مثل زبان C هر `else` به نزدیک‌ترین `if` درونی می‌چسبه. |

## ۴. ساختار درخت نحو انتزاعی (AST)

هر گره توی درخت (`src/ast.hpp`) از کلاس `Node` ساخته می‌شه و این اطلاعات رو نگه می‌داره:
* `kind`: نوع گره از مجموعه `NodeKind`.
* `loc`: خط و ستون اولین توکن سازنده گره در فایل ورودی.
* `text`: اسم شناسه، عملگر یا مقدار لیترال.
* `tokenIndex`: اندیس توکن اصلیش توی آرایه توکن‌ها (هایلایتر برای رنگ‌آمیزی دقیق از این اندیس استفاده می‌کنه).
* `type`: یه فیلد اختیاری برای نوع معنایی که در پایان فاز اول خالی (`std::nullopt` / `null`) می‌مونه تا توی فاز دوم (تحلیل معنایی) پر بشه.
* `children`: لیست فرزندان برچسب‌دار (مثل `left`، `right`، `cond`، `then`، `else`).

**انواع گره‌های درخت:**
* **برگ‌ها:** `Identifier`, `IntLiteral`, `BoolLiteral`, `StringLiteral`, `CharLiteral`, `SimpleType`
* **گره‌های داخلی:** `Program`, `VarDecl`, `FuncDecl`, `Param`, `ArrayType`, `Block`, `IfStmt`, `WhileStmt`, `ForStmt`, `ReturnStmt`, `PrintStmt`, `ExprStmt`, `AssignExpr`, `BinaryExpr`, `UnaryExpr`, `PostfixExpr`, `CallExpr`, `IndexExpr`, `ArrayInit`
* **گره خطا:** `Error` (وقتی یه زیرعبارت یا اعلان خراب باشه و پارسر بازیابی کنه، این گره جاش می‌شینه)

مثلاً اگه `bminor --ast` رو روی دستور `return n * factorial(n - 1);` اجرا کنیم، همچین خروجی‌ای می‌ده:

<div dir="ltr">

```text
ReturnStmt @3:5
  value: BinaryExpr('*') @3:12
    left: Identifier('n') @3:12
    right: CallExpr('factorial') @3:16
      callee: Identifier('factorial') @3:16
      arg[0]: BinaryExpr('-') @3:26
        left: Identifier('n') @3:26
        right: IntLiteral('1') @3:30
```

</div>

## ۵. بازیابی خطا (Panic-Mode)

اگه پارسر با دیدن اولین خطا متوقف بشه، عملاً به درد IDE نمی‌خوره. برای همین دو مکانیزم بازیابی گذاشتیم تا هم بقیه فایل تحلیل بشه و هم خطاهای الکی و زنجیره‌ای تولید نشن:

1. **درج مجازی توکن‌های جاافتاده (Soft Expect):** برای توکن‌های بسته‌کننده رایج مثل `;`، `)`، `]` و `}`، اگه کاربر فراموششون کرده باشه، خطا رو دقیقاً توی ستون بلافاصله بعد از توکن قبلی ثبت می‌کنیم ولی استثنا پرتاب نمی‌کنیم تا ساختار گره والد خراب نشه (مثلاً برای `if (n > 0 {` همچنان یه گره کامل `IfStmt` ساخته می‌شه).
2. **همگام‌سازی Panic-Mode:** توی خطاهای شدیدتر، تابع `fail()` خطا رو ثبت می‌کنه و با پرتاب یه استثنای داخلی به نزدیک‌ترین نقطه بازیابی توی حلقه `Block` یا `Program` برمی‌گرده:
   * **داخل بلوک (`Block`):** پارسر توکن‌ها رو رد می‌کنه تا برسه به `;` (مصرفش می‌کنه)، `}`، شروع یه دستور جدید (`if`, `for`, `while`, `return`, `print`) یا الگوی اعلان محلی (`IDENT ':'`).
   * **سطح فایل (`Program`):** تا رسیدن به `;` در عمق صفر آکولاد، `}` پایانی تابع یا شروع اعلان بعدی پیش می‌ره.
3. **تضمین پیشروی و برخورد با خطای لغوی:** اگه حلقه همگام‌سازی بدون جلو رفتن متوقف بشه، پارسر به اجبار یه توکن رد می‌کنه تا هیچ‌وقت توی حلقه بی‌نهایت گیر نکنه. توکن‌های `INVALID` که لکسر تولید کرده رو هم نادیده می‌گیره تا یه خطای لغوی دوباره به عنوان خطای نحوی گزارش نشه.
</div>