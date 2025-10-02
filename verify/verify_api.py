#!/usr/bin/env python3
"""
Autogenerate C code to verify that the Modal Pipe API has not changed.

This script scans the pipe_interfaces directory and the master header file,
then generates C code that verifies:
1. The number of interface definitions hasn't changed
2. The file names haven't changed
3. All interfaces are included in the master header file
4. Struct definitions haven't changed (size, members)
"""

import os
import re
from pathlib import Path
from dataclasses import dataclass
from typing import List, Dict, Optional

# Configuration
PIPE_INTERFACES_DIR = "../library/include/pipe_interfaces"
MASTER_HEADER_FILE = "../library/include/modal_pipe_interfaces.h"
OUTPUT_C_FILE = "verify_api.c"

# Structs to skip during verification
SKIP_STRUCTS = {"native_handle", "native_handle_t"}


@dataclass
class StructMember:
    """Represents a member of a struct"""
    name: str
    type_name: str
    offset: Optional[int] = None


@dataclass
class StructInfo:
    """Information about a struct definition"""
    name: str
    file_path: str
    members: List[StructMember]
    size_bytes: Optional[int] = None


@dataclass
class DefineInfo:
    """Information about a #define macro"""
    name: str
    value: str
    file_path: str


@dataclass
class EnumValue:
    """Represents a single value in an enum"""
    name: str
    value: Optional[int] = None


@dataclass
class EnumInfo:
    """Information about an enum definition"""
    name: str
    file_path: str
    values: List[EnumValue]


def scan_interface_files(interfaces_dir):
    """
    Scan the pipe_interfaces directory and return a list of header files.

    Returns:
        list: Sorted list of interface header filenames
    """
    interfaces_path = Path(interfaces_dir)
    if not interfaces_path.exists():
        raise FileNotFoundError(f"Directory not found: {interfaces_dir}")

    header_files = sorted([f.name for f in interfaces_path.glob("*.h")])
    return header_files


def parse_master_header(master_header):
    """
    Parse the master header file to extract included interface files.

    Returns:
        list: List of all included filenames from pipe_interfaces
    """
    master_path = Path(master_header)
    if not master_path.exists():
        raise FileNotFoundError(f"Master header not found: {master_header}")

    with open(master_path, 'r') as f:
        content = f.read()

    includes = []

    # Split content into lines for easier parsing
    lines = content.split('\n')

    for line in lines:
        # Parse all includes from pipe_interfaces, regardless of conditionals
        include_match = re.search(r'#include\s+[<"]pipe_interfaces/([^>"]+)[>"]', line)
        if include_match:
            filename = include_match.group(1)
            includes.append(filename)

    return includes


def remove_comments(text):
    """Remove C/C++ comments from text"""
    # Remove single-line comments
    text = re.sub(r'//.*?$', '', text, flags=re.MULTILINE)
    # Remove multi-line comments
    text = re.sub(r'/\*.*?\*/', '', text, flags=re.DOTALL)
    return text


def parse_struct_definitions(header_file):
    """
    Parse a header file to extract struct definitions.

    Returns:
        list: List of StructInfo objects
    """
    with open(header_file, 'r') as f:
        content = f.read()

    # Remove comments to avoid parsing issues
    content = remove_comments(content)

    structs = []

    # Pattern to match typedef struct definitions
    # Matches: typedef struct name { ... } name;
    # Also matches: typedef struct { ... } name;
    struct_pattern = re.compile(
        r'typedef\s+struct\s+(\w+)?\s*\{([^}]+)\}\s*(?:__attribute__\(\([^)]+\)\)\s*)?(\w+)\s*;',
        re.MULTILINE | re.DOTALL
    )

    for match in struct_pattern.finditer(content):
        struct_name_prefix = match.group(1)  # May be None
        struct_body = match.group(2)
        struct_name = match.group(3)

        # Skip structs in the skip list
        if struct_name in SKIP_STRUCTS or struct_name_prefix in SKIP_STRUCTS:
            continue

        # Parse members from struct body
        members = []
        # Split by semicolons to get individual member declarations
        member_declarations = [m.strip() for m in struct_body.split(';') if m.strip()]

        for decl in member_declarations:
            # Skip preprocessor directives, constructor definitions, etc.
            if decl.startswith('#') or '(' in decl or decl.startswith('//'):
                continue

            # Parse member: type name or type name[size]
            # Handle arrays like "float accl_ms2[3]"
            member_match = re.match(r'([\w\s\*]+?)\s+(\w+)(?:\[[\w\s]+\])?$', decl.strip())
            if member_match:
                type_name = member_match.group(1).strip()
                member_name = member_match.group(2).strip()
                members.append(StructMember(name=member_name, type_name=type_name))

        if members:  # Only add structs with parsed members
            structs.append(StructInfo(
                name=struct_name,
                file_path=str(header_file),
                members=members
            ))

    return structs


def parse_define_macros(header_file):
    """
    Parse a header file to extract #define macros with values.

    Returns:
        list: List of DefineInfo objects
    """
    # Skip mavlink header file entirely
    if 'mavlink' in str(header_file).lower():
        return []

    with open(header_file, 'r') as f:
        lines = f.readlines()

    defines = []

    for line in lines:
        # Skip comments
        if line.strip().startswith('//'):
            continue

        # Pattern to match #define macros with values
        # Matches: #define NAME value
        # Must have at least a name and a value (not just #define NAME)
        match = re.match(r'^\s*#define\s+([A-Z_][A-Z0-9_]*)\s+(.+)$', line)

        if match:
            define_name = match.group(1).strip()
            define_value = match.group(2).strip()

            # Clean up the value - remove trailing comments
            define_value = define_value.split('//')[0].strip()

            # Skip empty values
            if not define_value:
                continue

            # Skip function-like macros (those with parentheses immediately after name)
            # But allow values that start with parentheses (like numeric values)
            if '(' in define_name:
                continue

            # Skip mavlink-related defines
            if 'mavlink' in define_name.lower():
                continue

            defines.append(DefineInfo(
                name=define_name,
                value=define_value,
                file_path=str(header_file)
            ))

    return defines


def scan_all_structs(interfaces_dir):
    """
    Scan all interface header files and extract struct definitions.

    Returns:
        dict: Dictionary mapping struct names to StructInfo objects
    """
    interfaces_path = Path(interfaces_dir)
    if not interfaces_path.exists():
        raise FileNotFoundError(f"Directory not found: {interfaces_dir}")

    all_structs = {}

    for header_file in interfaces_path.glob("*.h"):
        structs = parse_struct_definitions(header_file)
        for struct in structs:
            if struct.name in all_structs:
                print(f"Warning: Duplicate struct name '{struct.name}' found in {header_file}")
            all_structs[struct.name] = struct

    return all_structs


def scan_all_defines(interfaces_dir):
    """
    Scan all interface header files and extract #define macros.

    Returns:
        dict: Dictionary mapping define names to DefineInfo objects
    """
    interfaces_path = Path(interfaces_dir)
    if not interfaces_path.exists():
        raise FileNotFoundError(f"Directory not found: {interfaces_dir}")

    all_defines = {}

    for header_file in interfaces_path.glob("*.h"):
        defines = parse_define_macros(header_file)
        for define in defines:
            if define.name in all_defines:
                # Allow duplicates if they have the same value
                if all_defines[define.name].value != define.value:
                    print(f"Warning: Duplicate define '{define.name}' with different values:")
                    print(f"  {all_defines[define.name].file_path}: {all_defines[define.name].value}")
                    print(f"  {define.file_path}: {define.value}")
            else:
                all_defines[define.name] = define

    return all_defines


def parse_enum_definitions(header_file):
    """
    Parse a header file to extract enum definitions.

    Returns:
        list: List of EnumInfo objects
    """
    with open(header_file, 'r') as f:
        content = f.read()

    # Remove comments to avoid parsing issues
    content = remove_comments(content)

    enums = []

    # Pattern to match typedef enum definitions
    # Matches: typedef enum name { ... } name;
    # Also matches: typedef enum { ... } name;
    enum_pattern = re.compile(
        r'typedef\s+enum\s+(\w+)?\s*\{([^}]+)\}\s*(\w+)\s*;',
        re.MULTILINE | re.DOTALL
    )

    for match in enum_pattern.finditer(content):
        enum_name_prefix = match.group(1)  # May be None
        enum_body = match.group(2)
        enum_name = match.group(3)

        # Parse enum values from enum body
        values = []

        # Split by comma to get individual value declarations
        value_declarations = [v.strip() for v in enum_body.split(',') if v.strip()]

        for decl in value_declarations:
            # Skip empty or preprocessor directives
            if not decl or decl.startswith('#'):
                continue

            # Parse enum value: NAME or NAME = value
            # Remove any trailing comments
            decl = decl.split('//')[0].strip()

            if '=' in decl:
                parts = decl.split('=')
                value_name = parts[0].strip()
                value_expr = parts[1].strip()
                # Try to evaluate simple integer expressions
                try:
                    # Handle hex values
                    if value_expr.startswith('0x'):
                        value_int = int(value_expr, 16)
                    else:
                        value_int = int(value_expr)
                    values.append(EnumValue(name=value_name, value=value_int))
                except ValueError:
                    # If we can't parse the value, store it as None
                    values.append(EnumValue(name=value_name, value=None))
            else:
                # No explicit value, will be auto-assigned by C
                values.append(EnumValue(name=decl.strip(), value=None))

        if values:  # Only add enums with parsed values
            enums.append(EnumInfo(
                name=enum_name,
                file_path=str(header_file),
                values=values
            ))

    return enums


def scan_all_enums(interfaces_dir):
    """
    Scan all interface header files and extract enum definitions.

    Returns:
        dict: Dictionary mapping enum names to EnumInfo objects
    """
    interfaces_path = Path(interfaces_dir)
    if not interfaces_path.exists():
        raise FileNotFoundError(f"Directory not found: {interfaces_dir}")

    all_enums = {}

    for header_file in interfaces_path.glob("*.h"):
        enums = parse_enum_definitions(header_file)
        for enum in enums:
            if enum.name in all_enums:
                print(f"Warning: Duplicate enum name '{enum.name}' found in {header_file}")
            all_enums[enum.name] = enum

    return all_enums


def compute_enum_values(all_enums):
    """
    Compile a temporary C program to compute the actual integer values of all enums.

    Args:
        all_enums: Dictionary mapping enum names to EnumInfo objects

    Returns:
        Updated all_enums with actual integer values filled in
    """
    import subprocess
    import tempfile
    import os

    # Get the absolute path to the library include directory
    script_dir = os.path.dirname(os.path.abspath(__file__))
    lib_include_dir = os.path.abspath(os.path.join(script_dir, '..', 'library', 'include'))

    # Generate a C program that prints enum values
    c_program = '''
#include <stdio.h>
#include <stddef.h>
#include <stdint.h>

#define EN_ION_BUF
#include <modal_pipe_interfaces.h>

int main() {
'''

    # Print enum values
    for enum_name, enum_info in sorted(all_enums.items()):
        for enum_value in enum_info.values:
            c_program += f'    printf("ENUM:{enum_name}:{enum_value.name}:%d\\n", (int){enum_value.name});\n'

    c_program += '''    return 0;
}
'''

    # Write to temporary file and compile
    with tempfile.NamedTemporaryFile(mode='w', suffix='.c', delete=False) as f:
        temp_c_file = f.name
        f.write(c_program)

    temp_exe_file = temp_c_file.replace('.c', '')

    try:
        # Compile the program with absolute include path
        compile_result = subprocess.run(
            ['gcc', temp_c_file, f'-I../library/include', f'-I.', '-o', temp_exe_file],
            capture_output=True,
            text=True
        )

        if compile_result.returncode != 0:
            raise RuntimeError(f"Failed to compile enum value checker: {compile_result.stderr}")

        # Run the program to get enum values
        run_result = subprocess.run([temp_exe_file], capture_output=True, text=True)

        if run_result.returncode != 0:
            raise RuntimeError(f"Failed to run enum value checker: {run_result.stderr}")

        # Parse the output
        for line in run_result.stdout.strip().split('\n'):
            if not line:
                continue
            parts = line.split(':')
            if parts[0] == 'ENUM':
                enum_name = parts[1]
                value_name = parts[2]
                value_int = int(parts[3])
                # Update the enum value in all_enums
                if enum_name in all_enums:
                    for enum_value in all_enums[enum_name].values:
                        if enum_value.name == value_name:
                            enum_value.value = value_int

        return all_enums

    finally:
        # Clean up temporary files
        if os.path.exists(temp_c_file):
            os.remove(temp_c_file)
        if os.path.exists(temp_exe_file):
            os.remove(temp_exe_file)


def compute_struct_sizes(all_structs):
    """
    Compile a temporary C program to compute the actual sizes of all structs
    and offsets of all members.

    Args:
        all_structs: Dictionary mapping struct names to StructInfo objects

    Returns:
        tuple: (struct_sizes dict, updated all_structs with member offsets)
    """
    import subprocess
    import tempfile
    import os

    # Get the absolute path to the library include directory
    script_dir = os.path.dirname(os.path.abspath(__file__))
    lib_include_dir = os.path.abspath(os.path.join(script_dir, '..', 'library', 'include'))

    # Generate a C program that prints struct sizes and member offsets
    c_program = '''
#include <stdio.h>
#include <stddef.h>
#include <stdint.h>

#define EN_ION_BUF
#include <modal_pipe_interfaces.h>

int main() {
'''

    # Print struct sizes
    for struct_name in sorted(all_structs.keys()):
        c_program += f'    printf("SIZE:{struct_name}:%zu\\n", sizeof({struct_name}));\n'

    # Print member offsets
    for struct_name, struct_info in sorted(all_structs.items()):
        for member in struct_info.members:
            c_program += f'    printf("OFFSET:{struct_name}:{member.name}:%zu\\n", offsetof({struct_name}, {member.name}));\n'

    c_program += '''    return 0;
}
'''

    # Write to temporary file and compile
    with tempfile.NamedTemporaryFile(mode='w', suffix='.c', delete=False) as f:
        temp_c_file = f.name
        f.write(c_program)

    temp_exe_file = temp_c_file.replace('.c', '')

    try:
        # Compile the program with absolute include path
        compile_result = subprocess.run(
            ['gcc', temp_c_file, f'-I../library/include', f'-I.', '-o', temp_exe_file],
            capture_output=True,
            text=True
        )

        if compile_result.returncode != 0:
            raise RuntimeError(f"Failed to compile size checker: {compile_result.stderr}")

        # Run the program to get sizes
        run_result = subprocess.run([temp_exe_file], capture_output=True, text=True)

        if run_result.returncode != 0:
            raise RuntimeError(f"Failed to run size checker: {run_result.stderr}")

        # Parse the output
        struct_sizes = {}
        for line in run_result.stdout.strip().split('\n'):
            if not line:
                continue
            parts = line.split(':')
            if parts[0] == 'SIZE':
                struct_name = parts[1]
                size_str = parts[2]
                struct_sizes[struct_name] = int(size_str)
            elif parts[0] == 'OFFSET':
                struct_name = parts[1]
                member_name = parts[2]
                offset_str = parts[3]
                # Update the member offset in all_structs
                if struct_name in all_structs:
                    for member in all_structs[struct_name].members:
                        if member.name == member_name:
                            member.offset = int(offset_str)

        return struct_sizes, all_structs

    finally:
        # Clean up temporary files
        if os.path.exists(temp_c_file):
            os.remove(temp_c_file)
        if os.path.exists(temp_exe_file):
            os.remove(temp_exe_file)


def generate_struct_checks(all_structs, struct_sizes):
    """
    Generate C code for compile-time struct verification.

    Args:
        all_structs: Dictionary mapping struct names to StructInfo objects
        struct_sizes: Dictionary mapping struct names to their sizes in bytes

    Returns:
        str: C code for struct checks
    """
    c_code = '''
// Include necessary headers for struct definitions
#include <stddef.h>
#include <stdint.h>

// Define EN_ION_BUF to include ion buffer structs
#define EN_ION_BUF
#include "../library/include/modal_pipe_interfaces.h"

// Static assertions for struct verification
// These will cause compile-time errors if structs change
'''

    # Generate static assertions for each struct
    sorted_structs = sorted(all_structs.items())

    for struct_name, struct_info in sorted_structs:
        expected_size = struct_sizes.get(struct_name, 0)
        c_code += f'\n// Verify {struct_name}\n'
        c_code += f'// Expected size: {expected_size} bytes\n'
        c_code += f'// Expected members: {len(struct_info.members)}\n'

        # List expected members with their offsets
        for i, member in enumerate(struct_info.members):
            offset_str = f'offset {member.offset}' if member.offset is not None else 'offset unknown'
            c_code += f'//   {i}: {member.type_name} {member.name} ({offset_str})\n'

        # Static assertion to verify struct size hasn't changed
        c_code += f'_Static_assert(sizeof({struct_name}) == {expected_size}, "ERROR: {struct_name} size changed! Expected {expected_size} bytes");\n'

        # Static assertions to verify each member exists at the expected offset
        for member in struct_info.members:
            if member.offset is not None:
                c_code += f'_Static_assert(offsetof({struct_name}, {member.name}) == {member.offset}, "ERROR: {struct_name}.{member.name} offset changed! Expected {member.offset}");\n'

    return c_code


def generate_struct_runtime_checks(all_structs):
    """
    Generate C code for runtime struct verification.

    Args:
        all_structs: Dictionary mapping struct names to StructInfo objects

    Returns:
        str: C code for runtime struct checks
    """
    c_code = '''
int verify_struct_definitions() {
    printf("Verifying struct definitions...\\n");
    int errors = 0;

'''

    # Store expected struct information
    c_code += '    // Expected struct sizes and member counts\n'
    c_code += '    struct {\n'
    c_code += '        const char* name;\n'
    c_code += '        size_t expected_size;\n'
    c_code += '        int expected_member_count;\n'
    c_code += '        const char* members[50];  // Max 50 members per struct\n'
    c_code += '    } expected_structs[] = {\n'

    sorted_structs = sorted(all_structs.items())
    for struct_name, struct_info in sorted_structs:
        member_names = ', '.join([f'"{m.name}"' for m in struct_info.members])
        c_code += f'        {{"{struct_name}", sizeof({struct_name}), {len(struct_info.members)}, {{{member_names}}}}},\n'

    c_code += '''    };

    int num_structs = sizeof(expected_structs) / sizeof(expected_structs[0]);

    for (int i = 0; i < num_structs; i++) {
        // We already verified size at compile time with _Static_assert
        // This is just for runtime reporting
        printf("  %s: size=%zu bytes, members=%d\\n",
               expected_structs[i].name,
               expected_structs[i].expected_size,
               expected_structs[i].expected_member_count);
    }

    if (errors == 0) {
        printf("  OK: Verified %d struct definitions\\n", num_structs);
    } else {
        printf("  ERROR: %d struct verification errors\\n", errors);
    }

    return errors;
}

'''
    return c_code


def generate_define_checks(all_defines):
    """
    Generate C code for compile-time #define macro verification.

    Args:
        all_defines: Dictionary mapping define names to DefineInfo objects

    Returns:
        str: C code for #define checks
    """
    c_code = '''
// Static assertions for #define macro verification
// These will cause compile-time errors if #define values change
'''

    sorted_defines = sorted(all_defines.items())

    for define_name, define_info in sorted_defines:
        # Get the filename for documentation
        filename = Path(define_info.file_path).name
        c_code += f'\n// Verify {define_name} from {filename}\n'
        c_code += f'// Expected value: {define_info.value}\n'

        # Generate static assertion
        # We need to be careful with string defines (they won't work with ==)
        # Only generate assertions for numeric/hex values
        value = define_info.value.strip()

        # Skip defines that contain sizeof() with types that may not be available
        if 'sizeof' in value:
            # Check if it's a mavlink type or other conditional type
            if 'mavlink' in value.lower():
                c_code += f'// Note: {define_name} uses sizeof() with conditionally included type, skipping compile-time check\n'
                continue

        # Check if it's a numeric value (hex, decimal, or expression with parentheses)
        # Also allow sizeof() for types that are definitely available
        is_numeric = (
            value.startswith('(') or
            value.startswith('0x') or
            'sizeof' in value or
            value.replace('-', '').replace('+', '').replace('<<', '').replace('>>', '').replace('*', '').replace(' ', '').replace('(', '').replace(')', '').replace('f', '').replace('.', '').isdigit()
        )

        if is_numeric:
            # For numeric values, we can use static assert with ==
            c_code += f'_Static_assert({define_name} == {value}, "ERROR: {define_name} value changed! Expected {value}");\n'
        else:
            # For non-numeric values (strings, expressions with identifiers), just document them
            c_code += f'// Note: {define_name} is a non-numeric value, skipping compile-time check\n'

    return c_code


def generate_define_runtime_checks(all_defines):
    """
    Generate C code for runtime #define macro reporting.

    Args:
        all_defines: Dictionary mapping define names to DefineInfo objects

    Returns:
        str: C code for runtime #define reporting
    """
    c_code = '''
int verify_define_macros() {
    printf("Verifying #define macros...\\n");
    int errors = 0;

'''

    c_code += '    // Expected #define values\n'
    c_code += '    struct {\n'
    c_code += '        const char* name;\n'
    c_code += '        const char* expected_value;\n'
    c_code += '    } expected_defines[] = {\n'

    sorted_defines = sorted(all_defines.items())
    for define_name, define_info in sorted_defines:
        # Escape the value for C string
        escaped_value = define_info.value.replace('\\', '\\\\').replace('"', '\\"')
        c_code += f'        {{"{define_name}", "{escaped_value}"}},\n'

    c_code += '''    };

    int num_defines = sizeof(expected_defines) / sizeof(expected_defines[0]);

    for (int i = 0; i < num_defines; i++) {
        // We already verified numeric values at compile time with _Static_assert
        // This is just for runtime reporting
        printf("  %s: %s\\n",
               expected_defines[i].name,
               expected_defines[i].expected_value);
    }

    if (errors == 0) {
        printf("  OK: Verified %d #define macros\\n", num_defines);
    } else {
        printf("  ERROR: %d #define verification errors\\n", errors);
    }

    return errors;
}

'''
    return c_code


def generate_enum_checks(all_enums):
    """
    Generate C code for compile-time enum verification.

    Args:
        all_enums: Dictionary mapping enum names to EnumInfo objects

    Returns:
        str: C code for enum checks
    """
    c_code = '''
// Static assertions for enum verification
// These will cause compile-time errors if enums change
'''

    sorted_enums = sorted(all_enums.items())

    for enum_name, enum_info in sorted_enums:
        filename = Path(enum_info.file_path).name
        c_code += f'\n// Verify {enum_name} from {filename}\n'
        c_code += f'// Expected values: {len(enum_info.values)}\n'

        # List all expected enum values
        for i, enum_value in enumerate(enum_info.values):
            if enum_value.value is not None:
                c_code += f'//   {i}: {enum_value.name} = {enum_value.value}\n'
            else:
                c_code += f'//   {i}: {enum_value.name}\n'

        # Generate compile-time checks for each enum value
        # 1. Check that the enum value exists (will fail to compile if removed)
        # 2. Check that the value matches the expected integer value
        for enum_value in enum_info.values:
            # This creates a compile-time check that the enum value exists
            c_code += f'_Static_assert((int){enum_value.name} >= 0 || (int){enum_value.name} < 0, "ERROR: {enum_name}.{enum_value.name} does not exist!");\n'

            # If we know the expected integer value, verify it
            if enum_value.value is not None:
                c_code += f'_Static_assert((int){enum_value.name} == {enum_value.value}, "ERROR: {enum_name}.{enum_value.name} value changed! Expected {enum_value.value}");\n'

    return c_code


def generate_enum_runtime_checks(all_enums):
    """
    Generate C code for runtime enum reporting.

    Args:
        all_enums: Dictionary mapping enum names to EnumInfo objects

    Returns:
        str: C code for runtime enum checks
    """
    c_code = '''
int verify_enum_definitions() {
    printf("Verifying enum definitions...\\n");
    int errors = 0;

'''

    c_code += '    // Expected enum information\n'
    c_code += '    struct {\n'
    c_code += '        const char* name;\n'
    c_code += '        int value_count;\n'
    c_code += '        const char* values[50];  // Max 50 values per enum\n'
    c_code += '    } expected_enums[] = {\n'

    sorted_enums = sorted(all_enums.items())
    for enum_name, enum_info in sorted_enums:
        value_names = ', '.join([f'"{v.name}"' for v in enum_info.values])
        c_code += f'        {{"{enum_name}", {len(enum_info.values)}, {{{value_names}}}}},\n'

    c_code += '''    };

    int num_enums = sizeof(expected_enums) / sizeof(expected_enums[0]);

    for (int i = 0; i < num_enums; i++) {
        printf("  %s: %d values\\n",
               expected_enums[i].name,
               expected_enums[i].value_count);

        // Print each enum value
        for (int j = 0; j < expected_enums[i].value_count; j++) {
            printf("    - %s\\n", expected_enums[i].values[j]);
        }
    }

    if (errors == 0) {
        printf("  OK: Verified %d enum definitions\\n", num_enums);
    } else {
        printf("  ERROR: %d enum verification errors\\n", errors);
    }

    return errors;
}

'''
    return c_code


def generate_verification_code(interface_files, master_includes, all_structs, struct_sizes, all_defines, all_enums):
    """
    Generate C code to verify the API hasn't changed.

    Args:
        interface_files: List of interface header filenames
        master_includes: List of included files from master header
        all_structs: Dictionary mapping struct names to StructInfo objects
        struct_sizes: Dictionary mapping struct names to their sizes in bytes
        all_defines: Dictionary mapping define names to DefineInfo objects
        all_enums: Dictionary mapping enum names to EnumInfo objects
    """
    # Include all header files including magic_number.h

    c_code = f'''/*******************************************************************************
 * Copyright 2025 ModalAI Inc.
 *
 * This file is auto-generated by verify_api.py
 * DO NOT EDIT MANUALLY
 *
 * This code verifies that the Modal Pipe API has not changed by checking:
 * 1. The number of interface definitions
 * 2. The interface file names
 * 3. That all interfaces are included in the master header
 * 4. Struct definitions (size and members)
 * 5. #define macro values
 * 6. Enum definitions (values and order)
 ******************************************************************************/

#include <stdio.h>
#include <string.h>

// Expected interface count (including all header files)
#define EXPECTED_INTERFACE_COUNT {len(interface_files)}

// Expected interface filenames
static const char* expected_interfaces[] = {{
'''

    for filename in interface_files:
        c_code += f'    "{filename}",\n'

    c_code += '''};

// Interfaces that should be included in master header
static const char* expected_master_includes[] = {
'''

    for filename in master_includes:
        c_code += f'    "{filename}",\n'

    c_code += f'''
}};

#define EXPECTED_MASTER_INCLUDES_COUNT {len(master_includes)}
'''

    # Add struct verification code
    c_code += generate_struct_checks(all_structs, struct_sizes)
    c_code += generate_struct_runtime_checks(all_structs)

    # Add define verification code
    c_code += generate_define_checks(all_defines)
    c_code += generate_define_runtime_checks(all_defines)

    # Add enum verification code
    c_code += generate_enum_checks(all_enums)
    c_code += generate_enum_runtime_checks(all_enums)

    c_code += '''

#include <dirent.h>
#include <sys/stat.h>
#include <stdlib.h>

#define INTERFACES_DIR "../library/include/pipe_interfaces"
#define MASTER_HEADER "../library/include/modal_pipe_interfaces.h"

int verify_interface_count() {
    printf("Verifying interface count...\\n");

    // Count actual files in directory
    DIR *dir = opendir(INTERFACES_DIR);
    if (!dir) {
        printf("ERROR: Cannot open directory %s\\n", INTERFACES_DIR);
        return -1;
    }

    int actual_count = 0;
    char actual_files[100][256];  // Store actual filenames
    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        if (entry->d_type == DT_REG && strstr(entry->d_name, ".h") != NULL) {
            if (actual_count < 100) {
                strncpy(actual_files[actual_count], entry->d_name, 255);
                actual_files[actual_count][255] = '\\0';
            }
            actual_count++;
        }
    }
    closedir(dir);

    if (actual_count != EXPECTED_INTERFACE_COUNT) {
        printf("ERROR: Interface count mismatch!\\n");
        printf("  Expected: %d\\n", EXPECTED_INTERFACE_COUNT);
        printf("  Found in directory: %d\\n", actual_count);

        // Find and print unexpected files
        if (actual_count > EXPECTED_INTERFACE_COUNT) {
            printf("\\n  Unexpected files found:\\n");
            for (int i = 0; i < actual_count && i < 100; i++) {
                int found = 0;
                for (int j = 0; j < EXPECTED_INTERFACE_COUNT; j++) {
                    if (strcmp(actual_files[i], expected_interfaces[j]) == 0) {
                        found = 1;
                        break;
                    }
                }
                if (!found) {
                    printf("    - %s\\n", actual_files[i]);
                }
            }
        }
        return -1;
    }
    printf("  OK: Found %d interfaces in directory\\n", EXPECTED_INTERFACE_COUNT);
    return 0;
}

int verify_interface_names() {
    printf("Verifying interface names...\\n");

    int expected_count = sizeof(expected_interfaces) / sizeof(expected_interfaces[0]);

    for (int i = 0; i < expected_count; i++) {
        char filepath[512];
        snprintf(filepath, sizeof(filepath), "%s/%s", INTERFACES_DIR, expected_interfaces[i]);

        struct stat st;
        if (stat(filepath, &st) != 0) {
            printf("ERROR: Expected interface file not found: %s\\n", expected_interfaces[i]);
            return -1;
        }
    }

    printf("  OK: All %d expected interface files exist\\n", expected_count);
    return 0;
}

int verify_master_header_includes() {
    printf("Verifying master header includes...\\n");

    FILE *fp = fopen(MASTER_HEADER, "r");
    if (!fp) {
        printf("ERROR: Cannot open master header: %s\\n", MASTER_HEADER);
        return -1;
    }

    char *content = NULL;
    size_t content_size = 0;
    fseek(fp, 0, SEEK_END);
    content_size = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    content = malloc(content_size + 1);
    if (!content) {
        fclose(fp);
        printf("ERROR: Memory allocation failed\\n");
        return -1;
    }

    fread(content, 1, content_size, fp);
    content[content_size] = '\\0';
    fclose(fp);

    // Check all includes
    int include_count = sizeof(expected_master_includes) / sizeof(expected_master_includes[0]);
    for (int i = 0; i < include_count; i++) {
        char search_str[256];
        snprintf(search_str, sizeof(search_str), "pipe_interfaces/%s", expected_master_includes[i]);
        if (strstr(content, search_str) == NULL) {
            printf("ERROR: Expected include not found in master header: %s\\n", expected_master_includes[i]);
            free(content);
            return -1;
        }
    }

    printf("  OK: All %d includes found in master header\\n", include_count);
    free(content);
    return 0;
}

int main() {
    int result = 0;

    printf("\\n=== Modal Pipe API Verification ===\\n\\n");

    result |= verify_interface_count();
    result |= verify_interface_names();
    result |= verify_master_header_includes();
    result |= verify_struct_definitions();
    result |= verify_define_macros();
    result |= verify_enum_definitions();

    if (result == 0) {
        printf("\\n=== ALL CHECKS PASSED ===\\n");
    } else {
        printf("\\n=== VERIFICATION FAILED ===\\n");
    }

    return result;
}
'''

    return c_code


def main():
    """Main function to generate verification code."""
    print("Scanning pipe_interfaces directory...")
    interface_files = scan_interface_files(PIPE_INTERFACES_DIR)
    print(f"  Found {len(interface_files)} interface files")

    print("Parsing master header file...")
    master_includes = parse_master_header(MASTER_HEADER_FILE)
    print(f"  Found {len(master_includes)} includes in master header")

    print("Scanning struct definitions...")
    all_structs = scan_all_structs(PIPE_INTERFACES_DIR)
    print(f"  Found {len(all_structs)} struct definitions")
    for struct_name, struct_info in sorted(all_structs.items()):
        print(f"    - {struct_name}: {len(struct_info.members)} members")

    print("Computing struct sizes and member offsets...")
    struct_sizes, all_structs = compute_struct_sizes(all_structs)
    print(f"  Computed sizes for {len(struct_sizes)} structs")
    for struct_name, size in sorted(struct_sizes.items()):
        print(f"    - {struct_name}: {size} bytes")

    print("Scanning #define macros...")
    all_defines = scan_all_defines(PIPE_INTERFACES_DIR)
    print(f"  Found {len(all_defines)} #define macros")
    for define_name, define_info in sorted(all_defines.items()):
        print(f"    - {define_name}: {define_info.value}")

    print("Scanning enum definitions...")
    all_enums = scan_all_enums(PIPE_INTERFACES_DIR)
    print(f"  Found {len(all_enums)} enum definitions")

    print("Computing enum values...")
    all_enums = compute_enum_values(all_enums)
    print(f"  Computed values for {len(all_enums)} enums")
    for enum_name, enum_info in sorted(all_enums.items()):
        print(f"    - {enum_name}: {len(enum_info.values)} values")
        for enum_value in enum_info.values:
            if enum_value.value is not None:
                print(f"        {enum_value.name} = {enum_value.value}")
            else:
                print(f"        {enum_value.name}")

    print("Generating verification code...")
    c_code = generate_verification_code(interface_files, master_includes, all_structs, struct_sizes, all_defines, all_enums)

    # Create output directory if it doesn't exist
    output_path = Path(OUTPUT_C_FILE)
    output_path.parent.mkdir(parents=True, exist_ok=True)

    # Write the generated code
    with open(OUTPUT_C_FILE, 'w') as f:
        f.write(c_code)

    print(f"Generated verification code: {OUTPUT_C_FILE}")
    print("Done!")


if __name__ == "__main__":
    main()
