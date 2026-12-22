import { defineConfig } from 'astro/config';
import starlight from '@astrojs/starlight';

export default defineConfig({
  site: 'https://miyako.github.io',
  base: '/Kotoba-Whisper',
  trailingSlash: 'always',
  integrations: [
    starlight({
      title: 'Kotoba-Whisper for 4D',
      description: 'Offline Japanese speech-to-text for 4D applications.',
      favicon: '/favicon.svg',
      customCss: ['./src/styles/theme.css'],
      social: [{ icon: 'github', label: 'GitHub', href: 'https://github.com/miyako/Kotoba-Whisper' }],
      sidebar: [
        { label: 'Start here', items: ['start/installation', 'start/model', 'start/tutorial'] },
        { label: 'Guides', items: ['guides/audio', 'guides/troubleshooting'] },
        { label: 'Reference', items: ['reference/api', 'reference/errors', 'reference/cli'] },
      ],
    }),
  ],
});
