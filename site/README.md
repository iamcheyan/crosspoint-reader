# CrossPoint website

A trilingual, paper-inspired introduction to the iamcheyan/crosspoint-reader fork. The static site lives in `site/` and is deployed to GitHub Pages at `crosspoint.iamcheyan.com` by `.github/workflows/deploy-website.yml` when changes reach the `website` branch.

## Local preview

```sh
python3 -m http.server 8000 --directory site
```

The site uses plain HTML, CSS, and JavaScript with English, Simplified Chinese, and Japanese copy. The language choice is saved in the current browser. The cover photograph is from the repository's existing `docs/images/cover.jpg`.
