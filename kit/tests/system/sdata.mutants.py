[('files', 'fd = open_plain(f->path); else if', '; else if', 'sdatabyfd'), ('files', 'else if (u64 r = open_file(f->path, 0, fd)) return r; st32(m + out, fd);', 'st32(m + out, fd ? fd : A(0));', 'sdatabyfd'),
 ('files', '{ file_close(fd, false); fd = open_plain(n); }', 'fd = open_plain(n);', 'sdatabyfd')]
