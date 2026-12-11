use proc_macro::TokenStream;
use quote::quote;
use syn::parse::{Parse, ParseStream};
use syn::punctuated::Punctuated;
use syn::{DeriveInput, Ident, ItemFn, LitInt, LitStr, Token, parse_macro_input};

struct ContainerArgs {
    arena: usize,
    heap: usize,
}

impl Default for ContainerArgs {
    fn default() -> Self {
        Self {
            arena: 131_072,
            heap: 262_144,
        }
    }
}

impl Parse for ContainerArgs {
    fn parse(input: ParseStream<'_>) -> syn::Result<Self> {
        let mut out = Self::default();
        while !input.is_empty() {
            let key: Ident = input.parse()?;
            input.parse::<Token![=]>()?;
            let val: LitInt = input.parse()?;
            match key.to_string().as_str() {
                "arena" => out.arena = val.base10_parse()?,
                "heap" => out.heap = val.base10_parse()?,
                other => {
                    return Err(syn::Error::new(
                        key.span(),
                        format!(
                            "unknown container attribute '{other}' (expected 'arena' or 'heap')"
                        ),
                    ));
                }
            }
            if input.peek(Token![,]) {
                input.parse::<Token![,]>()?;
            }
        }
        Ok(out)
    }
}

#[proc_macro_attribute]
pub fn container(attr: TokenStream, item: TokenStream) -> TokenStream {
    let args = parse_macro_input!(attr as ContainerArgs);
    let func = parse_macro_input!(item as ItemFn);
    let fn_name = &func.sig.ident;
    let arena_len = args.arena;
    let heap_len = args.heap;

    let expanded = quote! {
        #func

        #[cfg(target_arch = "wasm32")]
        #[global_allocator]
        static __VELDA_ALLOC: ::velda_sdk::BumpAllocator<#heap_len> =
            ::velda_sdk::BumpAllocator::new();

        static mut __VELDA_ARENA: [u8; #arena_len] = [0u8; #arena_len];

        #[unsafe(no_mangle)]
        pub extern "C" fn velda_arena_ptr() -> i32 {
            core::ptr::addr_of_mut!(__VELDA_ARENA) as i32
        }

        #[unsafe(no_mangle)]
        pub extern "C" fn velda_arena_len() -> i32 {
            #arena_len as i32
        }

        #[unsafe(no_mangle)]
        pub extern "C" fn velda_handle(ctx_ptr: i32) -> i32 {
            #[cfg(target_arch = "wasm32")]
            __VELDA_ALLOC.reset();

            let code = ::velda_sdk::__private::run_container(ctx_ptr, |req| {
                ::velda_sdk::IntoResponse::into_response(#fn_name(req))
            });

            #[cfg(target_arch = "wasm32")]
            __VELDA_ALLOC.reset();

            code
        }
    };

    TokenStream::from(expanded)
}

struct ScriptArgs {
    header_mode: u8,
    body_mode: u8,
    header_max: u32,
    body_max: u32,
    heap: usize,
}

impl Default for ScriptArgs {
    fn default() -> Self {
        Self {
            header_mode: 2, // RefMut
            body_mode: 0,   // None
            header_max: 0,
            body_max: 0,
            heap: 131_072,
        }
    }
}

impl Parse for ScriptArgs {
    fn parse(input: ParseStream<'_>) -> syn::Result<Self> {
        let mut out = Self::default();
        while !input.is_empty() {
            let key: Ident = input.parse()?;
            input.parse::<Token![=]>()?;
            match key.to_string().as_str() {
                "headers" => {
                    let v: Ident = input.parse()?;
                    out.header_mode = match v.to_string().as_str() {
                        "none" => 0,
                        "ref" => 1,
                        "ref_mut" => 2,
                        "clone" => 3,
                        "clone_mut" => 4,
                        other => {
                            return Err(syn::Error::new(
                                v.span(),
                                format!("unknown headers mode '{other}'"),
                            ));
                        }
                    };
                }
                "body" => {
                    let v: Ident = input.parse()?;
                    out.body_mode = match v.to_string().as_str() {
                        "none" => 0,
                        "clone" => 1,
                        "clone_mut" => 2,
                        other => {
                            return Err(syn::Error::new(
                                v.span(),
                                format!("unknown body mode '{other}'"),
                            ));
                        }
                    };
                }
                "header_max" => {
                    let v: LitInt = input.parse()?;
                    out.header_max = v.base10_parse()?;
                }
                "body_max" => {
                    let v: LitInt = input.parse()?;
                    out.body_max = v.base10_parse()?;
                }
                "heap" => {
                    let v: LitInt = input.parse()?;
                    out.heap = v.base10_parse()?;
                }
                other => {
                    return Err(syn::Error::new(
                        key.span(),
                        format!("unknown script attribute '{other}'"),
                    ));
                }
            }
            if input.peek(Token![,]) {
                input.parse::<Token![,]>()?;
            }
        }
        if (out.header_mode == 3 || out.header_mode == 4) && out.header_max == 0 {
            out.header_max = 8192;
        }
        if (out.body_mode == 1 || out.body_mode == 2) && out.body_max == 0 {
            out.body_max = 65_536;
        }
        Ok(out)
    }
}

#[proc_macro_attribute]
pub fn script(attr: TokenStream, item: TokenStream) -> TokenStream {
    let args = parse_macro_input!(attr as ScriptArgs);
    let func = parse_macro_input!(item as ItemFn);
    let fn_name = &func.sig.ident;

    let hm = args.header_mode;
    let bm = args.body_mode;
    let hmax = args.header_max;
    let bmax = args.body_max;
    let hb = hmax.to_le_bytes();
    let bb = bmax.to_le_bytes();

    let min_arena = 96usize
        + 4096
        + (hmax as usize)
        + (bmax as usize)
        + 4096
        + if hm == 4 { hmax as usize } else { 0 }
        + if bm == 2 { bmax as usize } else { 0 };
    let arena_len = min_arena.next_multiple_of(4096).max(16_384);
    let heap_len = args.heap;

    let expanded = quote! {
        #func

        #[cfg(target_arch = "wasm32")]
        #[unsafe(link_section = "velda_meta")]
        #[used]
        static __VELDA_META: [u8; 16] = [
            b'V', b'L', b'D', b'M',
            1u8,
            #hm,
            #bm,
            0u8,
            #(#hb),*,
            #(#bb),*,
        ];

        #[cfg(target_arch = "wasm32")]
        #[global_allocator]
        static __VELDA_ALLOC: ::velda_sdk::BumpAllocator<#heap_len> =
            ::velda_sdk::BumpAllocator::new();

        static mut __VELDA_ARENA: [u8; #arena_len] = [0u8; #arena_len];

        #[unsafe(no_mangle)]
        pub extern "C" fn velda_arena_ptr() -> i32 {
            core::ptr::addr_of_mut!(__VELDA_ARENA) as i32
        }

        #[unsafe(no_mangle)]
        pub extern "C" fn velda_arena_len() -> i32 {
            #arena_len as i32
        }

        #[unsafe(no_mangle)]
        pub extern "C" fn velda_handle(ctx_ptr: i32) -> i32 {
            #[cfg(target_arch = "wasm32")]
            __VELDA_ALLOC.reset();

            let code = ::velda_sdk::__private::run_script(ctx_ptr, |req| #fn_name(req));

            #[cfg(target_arch = "wasm32")]
            __VELDA_ALLOC.reset();

            code
        }
    };

    TokenStream::from(expanded)
}

#[proc_macro_derive(FromRow, attributes(velda))]
pub fn derive_from_row(input: TokenStream) -> TokenStream {
    let input = parse_macro_input!(input as DeriveInput);
    let name = &input.ident;

    let syn::Data::Struct(data) = &input.data else {
        return syn::Error::new_spanned(&input, "FromRow can only be derived on structs")
            .to_compile_error()
            .into();
    };
    let syn::Fields::Named(fields) = &data.fields else {
        return syn::Error::new_spanned(&input, "FromRow requires named struct fields")
            .to_compile_error()
            .into();
    };

    let mut field_inits = Vec::new();
    for f in &fields.named {
        let ident = f.ident.as_ref().unwrap();
        let mut col_name = ident.to_string();
        for attr in &f.attrs {
            if attr.path().is_ident("velda") {
                let Ok(nested) =
                    attr.parse_args_with(Punctuated::<syn::Meta, Token![,]>::parse_terminated)
                else {
                    continue;
                };
                for meta in nested {
                    if let syn::Meta::NameValue(nv) = meta
                        && nv.path.is_ident("rename")
                        && let syn::Expr::Lit(syn::ExprLit {
                            lit: syn::Lit::Str(s),
                            ..
                        }) = nv.value
                    {
                        col_name = s.value();
                    }
                }
            }
        }
        let col_lit = LitStr::new(&col_name, ident.span());
        field_inits.push(quote! {
            #ident: ::velda_sdk::postgres::FromSql::from_sql(row.get_raw(#col_lit), #col_lit)?
        });
    }

    let expanded = quote! {
        impl ::velda_sdk::postgres::FromRow for #name {
            fn from_row(row: &::velda_sdk::postgres::Row) -> ::core::result::Result<Self, ::velda_sdk::EtpError> {
                Ok(Self {
                    #(#field_inits),*
                })
            }
        }
    };

    TokenStream::from(expanded)
}
