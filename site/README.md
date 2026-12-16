# CrossPoint website

A trilingual, illustrated introduction to the iamcheyan/crosspoint-reader fork. The static site lives in `site/` and is deployed to GitHub Pages at `crosspoint.iamcheyan.com` by `.github/workflows/deploy-website.yml` when site changes reach the `main` branch.

## Local preview

```sh
python3 -m http.server 8000 --directory site
```

The site uses plain HTML, CSS, and JavaScript with Simplified Chinese, Japanese, and English copy. The language choice is saved in the current browser. The illustrations are drawn with HTML and CSS.
