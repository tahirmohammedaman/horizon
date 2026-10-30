#!/usr/bin/env python3
"""G13: how many balanced8 lines walk a king (a non-castling move off e1/e8) inside the book.

    py -3.12 docs/results/raw/g13-book-kingwalks.py > docs/results/raw/g13-book-kingwalks.log
"""
lines = [l.split() for l in open('testing/books/balanced8.book') if l.strip() and not l.startswith('#')]


def kingwalk(moves):
    for i, m in enumerate(moves):
        if i % 2 == 0 and m.startswith('e1') and m not in ('e1g1', 'e1c1'):
            return True
        if i % 2 == 1 and m.startswith('e8') and m not in ('e8g8', 'e8c8'):
            return True
    return False


walks = [' '.join(l) for l in lines if kingwalk(l)]
print(f'{len(walks)} of {len(lines)} lines move a king off e1/e8 (not castling) within the book: '
      f'{100 * len(walks) / len(lines):.1f}%')
print('first five:')
for w in walks[:5]:
    print('  ' + w)
