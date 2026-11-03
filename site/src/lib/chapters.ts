// The chapters: MDX files in src/chapters/, each holding only the connecting
// prose and the placed stories, games, clips and charts (site-plan.md).

export interface ChapterMeta {
  n: number;
  slug: string;
  title: string;
  blurb: string;
}

interface ChapterModule {
  frontmatter: ChapterMeta;
  default: any;
}

const modules = import.meta.glob<ChapterModule>("../chapters/*.mdx", { eager: true });

export const chapters = Object.values(modules)
  .map((m) => ({ ...m.frontmatter, Content: m.default }))
  .sort((a, b) => a.n - b.n);
