#!/usr/bin/env python3
# embed_webfiles.py v2.0 - Binary-safe version

import os
import re
import sys
import gzip
import hashlib
from pathlib import Path

# Served with "Content-Encoding: gzip". Other files (images, version.txt, which the firmware
# reads directly) stay uncompressed.
GZIP_CONTENT_TYPES = {'text/html', 'text/css', 'application/javascript', 'application/json',
                      'image/svg+xml'}

def get_content_type(filename):
    ext = Path(filename).suffix.lower()
    types = {
        '.html': 'text/html', '.css': 'text/css', '.js': 'application/javascript',
        '.json': 'application/json', '.png': 'image/png', '.jpg': 'image/jpeg',
        '.gif': 'image/gif', '.ico': 'image/x-icon', '.svg': 'image/svg+xml',
        '.txt': 'text/plain', '.xml': 'text/xml'
    }
    return types.get(ext, 'application/octet-stream')

def sanitize_variable_name(filename):
    name = Path(filename).name
    sanitized = ''.join(c if c.isalnum() else '_' for c in name)
    if sanitized and sanitized[0].isdigit():
        sanitized = 'file_' + sanitized
    return sanitized or 'unnamed_file'

def strip_source(filename, data):
    # Removes indentation, blank lines and whole-line comments. Line breaks stay, so neither the
    # rendering nor the automatic semicolon insertion changes. Minified files are left alone.
    ext = Path(filename).suffix.lower()
    if ext not in ('.js', '.css', '.html') or filename.endswith('.min.js'):
        return data
    text = data.decode('utf-8')
    # Whitespace counts inside template literals over several lines and preformatted elements
    if any(line.count('`') % 2 for line in text.splitlines()) or re.search(r'<(pre|textarea)\b', text):
        return data
    if ext == '.css':
        text = re.sub(r'/\*.*?\*/', '', text, flags=re.S)
    lines = (line.strip() for line in text.splitlines())
    return '\n'.join(line for line in lines if line
                     and not (ext == '.js' and line.startswith('//'))
                     and not (ext == '.html' and re.fullmatch(r'<!--(?:(?!-->).)*-->', line))
                     ).encode('utf-8')

def write_if_changed(path, content):
    # Keep timestamps of unchanged files so PlatformIO does not recompile them.
    if os.path.exists(path):
        with open(path, 'r', encoding='utf-8') as f:
            if f.read() == content:
                return
    with open(path, 'w', encoding='utf-8') as f:
        f.write(content)

def generate_header(file_path, filename):
    var_name = sanitize_variable_name(filename)
    content_type = get_content_type(filename)
    
    with open(file_path, 'rb') as f:
        data = strip_source(filename, f.read())
    
    checksum = hashlib.md5(data).hexdigest()[:8]
    
    gzipped = False
    if content_type in GZIP_CONTENT_TYPES:
        # mtime=0 keeps the output reproducible, so unchanged files are not recompiled
        compressed = gzip.compress(data, compresslevel=9, mtime=0)
        if len(compressed) < len(data):
            data = compressed
            gzipped = True
    
    header = f'''// Auto-generated: {filename} (v2.0 Binary-Safe)
#ifndef EMBEDDED_{var_name.upper()}_H
#define EMBEDDED_{var_name.upper()}_H

#include <Arduino.h>

const uint8_t embedded_{var_name}_data[] PROGMEM = {{
'''
    
    for i in range(0, len(data), 16):
        row = data[i:i+16]
        hex_vals = ', '.join(f'0x{b:02X}' for b in row)
        header += f'    {hex_vals}'
        if i + 16 < len(data):
            header += ','
        header += '\n'
    
    header += f'''}}; 

const size_t embedded_{var_name}_size = {len(data)};
const char embedded_{var_name}_content_type[] PROGMEM = "{content_type}";
const char embedded_{var_name}_filename[] PROGMEM = "{filename}";
const char embedded_{var_name}_checksum[] PROGMEM = "{checksum}";
const bool embedded_{var_name}_gzipped = {'true' if gzipped else 'false'};

#endif
'''
    return header, var_name

def main():
    print("="*70)
    print("DPVControl Embed v2.0 - Binary-Safe")
    print("="*70)
    
    root_dir = os.path.dirname(os.path.abspath(__file__))
    upload_dir = os.path.join(root_dir, 'upload')
    generated_dir = os.path.join(root_dir, 'src', 'generated')
    
    if not os.path.exists(upload_dir):
        print(f"ERROR: {upload_dir} not found")
        return 1
    
    os.makedirs(generated_dir, exist_ok=True)
    
    written_files = set()
    vars_list = []
    total_size = 0
    
    print("\nProcessing files:")
    for root, dirs, files in os.walk(upload_dir):
        for fname in sorted(files):
            if fname.startswith('.') or fname.endswith('.md'):
                continue
            
            fpath = os.path.join(root, fname)
            print(f"  {fname}...", end='')
            
            try:
                header, var_name = generate_header(fpath, fname)
                
                header_name = f'embedded_{var_name}.h'
                write_if_changed(os.path.join(generated_dir, header_name), header)
                written_files.add(header_name)
                
                fsize = os.path.getsize(fpath)
                packed = ' gzip' if f'embedded_{var_name}_gzipped = true' in header else ''
                total_size += fsize
                vars_list.append(var_name)
                
                print(f" OK ({fsize} bytes{packed})")
            except Exception as e:
                print(f" ERROR: {e}")
                return 1
    
    if not vars_list:
        print("No files to embed!")
        return 1
    
    # Generate registry
    print("\nGenerating registry...")
    
    registry_h = '''// Auto-generated registry (v2.0)
#ifndef EMBEDDED_FILES_REGISTRY_H
#define EMBEDDED_FILES_REGISTRY_H

#include <Arduino.h>

'''
    for vn in vars_list:
        registry_h += f'#include "embedded_{vn}.h"\n'
    
    registry_h += '''
struct EmbeddedFile {
    const char* filename;
    const char* content_type;
    const uint8_t* data;
    size_t size;
    const char* checksum;
    bool gzipped;
};

const EmbeddedFile embedded_files[] PROGMEM = {
'''
    
    for vn in vars_list:
        registry_h += f'''    {{
        embedded_{vn}_filename,
        embedded_{vn}_content_type,
        embedded_{vn}_data,
        embedded_{vn}_size,
        embedded_{vn}_checksum,
        embedded_{vn}_gzipped
    }},
'''
    
    registry_h += '''};

const size_t embedded_files_count = sizeof(embedded_files) / sizeof(embedded_files[0]);

const EmbeddedFile* findEmbeddedFile(const char* path);

#endif
'''
    
    registry_cpp = '''// Auto-generated registry implementation (v2.0)
#include "embedded_files_registry.h"
#include <string.h>

const EmbeddedFile* findEmbeddedFile(const char* path) {
    if (path && path[0] == '/') path++;
    if (!path || path[0] == '\\0') return nullptr;
    
    char buf[64];
    for (size_t i = 0; i < embedded_files_count; i++) {
        strcpy_P(buf, embedded_files[i].filename);
        if (strcmp(buf, path) == 0) {
            return &embedded_files[i];
        }
    }
    return nullptr;
}
'''
    
    write_if_changed(os.path.join(generated_dir, 'embedded_files_registry.h'), registry_h)
    write_if_changed(os.path.join(generated_dir, 'embedded_files_registry.cpp'), registry_cpp)
    written_files.update({'embedded_files_registry.h', 'embedded_files_registry.cpp'})
    
    # Remove headers of web files that no longer exist
    for f in os.listdir(generated_dir):
        if f.startswith('embedded_') and f.endswith(('.h', '.cpp')) and f not in written_files:
            os.remove(os.path.join(generated_dir, f))
    
    print("="*70)
    print(f"SUCCESS: {len(vars_list)} files embedded ({total_size} bytes)")
    print("="*70)
    
    return 0

if __name__ == "__main__":
    sys.exit(main())
