<div dir="rtl">

# B-Minor IDE Front-End (فاز اول و دوم)

پروژه درس اصول طراحی کامپایلر: پیاده‌سازی بخش جلویی کامپایلر و قابلیت‌های IDE برای زبان **B-Minor** به زبان **C++20** شامل تحلیلگر لغوی، تحلیلگر نحوی و AST، رنگ‌آمیز نحوی (فاز اول)، جدول نمادها، تحلیلگر معنایی سخت‌گیرانه، سیستم تشخیص خطاهای ساخت‌یافته و موتور تکمیل خودکار کد و Hover (فاز دوم).

## ساخت و اجرا

**لینوکس / macOS:**

<div dir="ltr">

```bash
cmake -B build && cmake --build build
ctest --test-dir build --output-on-failure                 # اجرای ۱۹۶ تست خودکار (فاز ۱ و ۲)
./build/bminor samples/valid_full.bm                       # خروجی رنگی ANSI در ترمینال
./build/bminor samples/semantic_valid.bm --symbols         # نمایش درخت حوزه‌ها و جدول نمادها
./build/bminor samples/valid_full.bm --ast                 # نمایش AST حاشیه‌نویسی‌شده با نوع
./build/bminor samples/semantic_errors.bm --json-diag      # گزارش ساخت‌یافته JSON خطا/هشدار/اطلاع
./build/bminor samples/semantic_errors.bm --html out.html  # تولید HTML مستقل با نمایش شدت خطاها
./build/bminor samples/completion_demo.bm --complete 4:8   # تکمیل خودکار وابسته به حوزه
./build/bminor samples/completion_demo.bm --hover 5:13     # نمایش اطلاعات Hover نماد
```

</div>

**ویندوز (PowerShell / CLion):**

<div dir="ltr">

```powershell
cmake -B build && cmake --build build
ctest --test-dir build --output-on-failure
.\build\bminor.exe samples\valid_full.bm
.\build\bminor.exe samples\semantic_valid.bm --symbols --no-info
.\build\bminor.exe samples\valid_full.bm --ast --no-diag
.\build\bminor.exe samples\semantic_errors.bm --json-diag
.\build\bminor.exe samples\semantic_errors.bm --html out.html
.\build\bminor.exe samples\completion_demo.bm --complete 4:8 --no-diag
.\build\bminor.exe samples\completion_demo.bm --complete 11:23 --no-diag
.\build\bminor.exe samples\completion_demo.bm --hover 5:13 --no-diag
```

</div>

کدهای خروج برنامه: `0` بدون خطا (هشدارها و Info باعث خروج غیرصفر نمی‌شوند)، `1` وجود خطای لغوی، نحوی یا معنایی، `2` خطای آرگومان ورودی یا باز کردن فایل.

## معماری و ساختار پروژه

<div dir="ltr">

```text
Source ─▶ Lexer ─▶ tokens ─▶ Parser ─▶ AST ─▶ SemanticAnalyzer ─┬─▶ Highlighter ─▶ ANSI / HTML
            │                  │                │ (types +      │
            └─ Diagnostic      └─ Diagnostic    │  SymbolTable) └─▶ IntelliSense ─▶ Completion / Hover
               (Lexical)          (Syntax)      └─ Diagnostic (Semantic: Error/Warning/Info)
```

</div>

| مسیر | مسئولیت |
| :--- | :--- |
| `src/diagnostic.hpp` | ساختار تشخیصی یکپارچه (`Lexical`/`Syntax`/`Semantic`، شدت، کد خطا، طول و خروجی JSON) |
| `src/token.*` | انواع توکن (`TokenType`)، موقعیت `{file, line, col}` و توابع کمکی |
| `src/lexer.*` | تحلیلگر لغوی (DFA دست‌ساز، طولانی‌ترین تطبیق، اولویت کلیدواژه و بازیابی خطا) |
| `src/ast.*` | گره‌های درخت نحو انتزاعی (`Node` شامل `endLoc`، `symbolId` و `type`)، `dumpAst` و `walk` |
| `src/parser.*` | تحلیلگر نحوی LL(2) بازگشتی نزولی به همراه بازیابی خطای Panic-Mode و `expectSoft` |
| `src/types.*` | سیستم نوع ساختاریافته B-Minor (اتمی، آرایه، تابع، نوع نگهبان `Error` و بررسی سازگاری) |
| `src/symbol_table.*` | جدول نمادهای درختی پایدار با ۹ فیلد الزامی و جستجوی حوزه مکان‌نما |
| `src/semantic.*` | تحلیلگر معنایی دومرحله‌ای (پاس اعلان‌ها + پاس حل نام و بررسی سخت‌گیرانه نوع‌ها) |
| `src/intellisense.*` | موتور تکمیل خودکار وابسته به حوزه/نوع، تطابق تقریبی (Fuzzy) و اطلاعات Hover |
| `src/highlighter.*` | رنگ‌آمیز مبتنی بر AST با پشتیبانی از ANSI و HTML/CSS (همراه با شدت خطا/هشدار/اطلاع) |
| `src/main.cpp` | رابط خط فرمان (CLI) |
| `tests/test_main.cpp` | ۱۳۰ تست فاز اول (لکسر، پارسر، بازیابی خطا، هایلایتر) |
| `tests/test_phase2_semantic.cpp` | ۴۳ تست فاز دوم (انواع، حوزه‌ها، پروتوتایپ‌ها، بررسی سخت‌گیرانه نوع، مقداردهی/استفاده‌نشده) |
| `tests/test_phase2_intellisense.cpp` | ۲۳ تست فاز دوم (تکمیل خودکار، آرگومان تابع، Fuzzy، Hover و JSON) |
| `samples/` | فایل‌های نمونه فاز اول و دوم (`valid_full.bm`, `semantic_valid.bm`, `semantic_errors.bm`, `completion_demo.bm`, ...) |
| `docs/lexical_spec.md` | مستندات عبارات منظم، دیاگرام DFA و قواعد اولویت توکن‌ها |
| `docs/grammar.md` | مستندات گرامر EBNF، بررسی بازگشت چپ، مجموعه‌های FIRST/FOLLOW و بازیابی خطا |
| `docs/semantic_spec.md` | مستندات جدول نمادها، قوانین نوع B-Minor، کدهای خطا/هشدار و معماری IntelliSense |

## پرچم‌های خط فرمان (CLI)

- `--tokens`: نمایش جریان توکن‌ها
- `--ast`: نمایش AST (حاشیه‌نویسی‌شده با نوع در پایان فاز دوم)
- `--symbols`: نمایش درخت حوزه‌ها و جدول نمادها
- `--ansi`: نمایش رنگی در ترمینال (پیش‌فرض در نبود سایر خروجی‌ها)
- `--html <file>`: تولید فایل HTML مستقل همراه با لیست تشخیصی رنگ‌بندی‌شده
- `--json-diag`: خروجی آرایه JSON تمام خطاها، هشدارها و پیام‌های Info
- `--complete <line:col>`: پیشنهادهای تکمیل خودکار وابسته به حوزه و نوع به صورت JSON
- `--hover <line:col>`: نمایش اطلاعات Hover نماد در موقعیت مشخص‌شده
- `--no-diag` / `--no-warn` / `--no-info`: کنترل فیلتر نمایش پیام‌های تشخیصی

## اعضای تیم (فاز دوم)

- نفر ۱: مانی مظاهری
- نفر ۲: یگانه محمدی
- نفر ۳: کیارش اخوان صدر

</div>
